package com.github.kchan438.supralink.installer;

import android.app.Activity;
import android.content.ActivityNotFoundException;
import android.content.Intent;
import android.net.ConnectivityManager;
import android.net.LinkProperties;
import android.net.Network;
import android.net.Uri;
import android.os.Bundle;
import android.text.Html;
import android.view.WindowManager;
import android.webkit.ValueCallback;
import android.webkit.WebChromeClient;
import android.webkit.WebResourceRequest;
import android.webkit.WebSettings;
import android.webkit.WebView;
import android.webkit.WebViewClient;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.net.InetAddress;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import java.util.Map;

/**
 * Runs the SupraLink installer and shows its page. The installer is the same Go program as on
 * Windows and macOS. It is packed as lib/ABI/libsupralinkinstaller.so so that Android extracts it
 * to the app's native library folder, the one place an app may run a program of its own from.
 * It serves its page on 127.0.0.1 and prints the page's address first.
 */
public final class MainActivity extends Activity {
    private static final String EXECUTABLE = "libsupralinkinstaller.so";
    private static final String LOOPBACK = "http://127.0.0.1:";
    private static final int LOG_LINES = 60;
    private static final int PICK_ZIP = 1;

    private final ArrayDeque<String> log = new ArrayDeque<>();
    private WebView page;
    private Process installer;
    private volatile String address;
    private ConnectivityManager connectivity;
    private ConnectivityManager.NetworkCallback dnsWatcher;
    private ValueCallback<Uri[]> pickedFiles;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        // An installation must not stop because the screen went off.
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        page = new WebView(this);
        WebSettings settings = page.getSettings();
        settings.setJavaScriptEnabled(true);
        settings.setDomStorageEnabled(true);
        settings.setAllowFileAccess(false);
        settings.setAllowContentAccess(false);
        page.setWebChromeClient(new WebChromeClient() {
            // Add local build opens the phone's file picker for a dashboard ZIP.
            @Override
            public boolean onShowFileChooser(WebView view, ValueCallback<Uri[]> callback, FileChooserParams params) {
                if (pickedFiles != null) {
                    pickedFiles.onReceiveValue(null);
                }
                pickedFiles = callback;
                Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT)
                        .addCategory(Intent.CATEGORY_OPENABLE)
                        .setType("*/*")
                        .putExtra(Intent.EXTRA_MIME_TYPES, new String[] {
                                "application/zip", "application/x-zip-compressed", "application/octet-stream"});
                try {
                    startActivityForResult(pick, PICK_ZIP);
                } catch (ActivityNotFoundException e) {
                    pickedFiles = null;
                    callback.onReceiveValue(null);
                    return false;
                }
                return true;
            }
        });
        page.setWebViewClient(new WebViewClient() {
            @Override
            public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest request) {
                Uri uri = request.getUrl();
                String text = uri.toString();
                if (address != null && text.startsWith(origin(address) + "/")) {
                    return false;
                }
                // GitHub links of the compatibility report open in the phone's browser.
                if ("https".equals(uri.getScheme())) {
                    try {
                        startActivity(new Intent(Intent.ACTION_VIEW, uri));
                    } catch (ActivityNotFoundException ignored) {
                        // No browser: the link stays closed.
                    }
                }
                return true;
            }
        });
        setContentView(page);
        connectivity = getSystemService(ConnectivityManager.class);
        watchDns();
        show("Starting the SupraLink installer…");
        new Thread(this::runInstaller, "installer").start();
    }

    @Override
    @SuppressWarnings("deprecation") // The file picker's result arrives here on every supported Android.
    protected void onActivityResult(int request, int result, Intent data) {
        if (request != PICK_ZIP || pickedFiles == null) {
            super.onActivityResult(request, result, data);
            return;
        }
        pickedFiles.onReceiveValue(WebChromeClient.FileChooserParams.parseResult(result, data));
        pickedFiles = null;
    }

    @Override
    @SuppressWarnings("deprecation") // The replacement needs Android 13; Back works the same everywhere.
    public void onBackPressed() {
        // Back leaves the installer running, as Home does; Quit on its page ends it.
        moveTaskToBack(true);
    }

    @Override
    protected void onDestroy() {
        if (dnsWatcher != null) {
            connectivity.unregisterNetworkCallback(dnsWatcher);
        }
        Process running;
        synchronized (this) {
            running = installer;
            installer = null;
        }
        if (running != null) {
            running.destroy();
        }
        page.destroy();
        super.onDestroy();
    }

    private void runInstaller() {
        File program = new File(getApplicationInfo().nativeLibraryDir, EXECUTABLE);
        ProcessBuilder builder = new ProcessBuilder(program.getPath(), "-no-browser").redirectErrorStream(true);
        Map<String, String> env = builder.environment();
        // Saved releases go to HOME/.cache/SupraLink, which Android keeps until the app is removed.
        env.put("HOME", getFilesDir().getPath());
        env.put("TMPDIR", getCacheDir().getPath());
        env.put("SUPRALINK_DNS_FILE", dnsFile().getPath());
        // Android 14 and later update their certificate authorities in this module.
        env.put("SSL_CERT_DIR", "/apex/com.android.conscrypt/cacerts:/system/etc/security/cacerts");
        Process process;
        try {
            process = builder.start();
        } catch (IOException e) {
            show("The installer could not start: " + e.getMessage());
            return;
        }
        synchronized (this) {
            if (isDestroyed()) {
                process.destroy();
                return;
            }
            installer = process;
        }
        try (BufferedReader output = new BufferedReader(
                new InputStreamReader(process.getInputStream(), StandardCharsets.UTF_8))) {
            String line;
            while ((line = output.readLine()) != null) {
                remember(line);
                if (address == null && line.startsWith(LOOPBACK)) {
                    final String url = line.trim();
                    address = url;
                    runOnUiThread(() -> page.loadUrl(url));
                }
            }
        } catch (IOException ignored) {
            // The installer ended; its exit code says how.
        }
        int code;
        try {
            code = process.waitFor();
        } catch (InterruptedException e) {
            return;
        }
        synchronized (this) {
            if (installer != process) {
                return; // The app is closing.
            }
            installer = null;
        }
        if (code == 0) {
            runOnUiThread(this::finishAndRemoveTask); // Quit on the installer's page.
        } else {
            show("The installer stopped (exit code " + code + "). Open the app again to restart it.\n\n" + recent());
        }
    }

    private static String origin(String url) {
        int path = url.indexOf('/', LOOPBACK.length());
        return path < 0 ? url : url.substring(0, path);
    }

    private synchronized void remember(String line) {
        log.addLast(line);
        while (log.size() > LOG_LINES) {
            log.removeFirst();
        }
    }

    private synchronized String recent() {
        return String.join("\n", log);
    }

    private void show(String text) {
        String html = "<html><head><meta name=\"viewport\" content=\"width=device-width, initial-scale=1\"></head>"
                + "<body style=\"font-family:sans-serif;padding:16px\"><pre style=\"white-space:pre-wrap\">"
                + Html.escapeHtml(text) + "</pre></body></html>";
        runOnUiThread(() -> page.loadDataWithBaseURL(null, html, "text/html", "utf-8", null));
    }

    private File dnsFile() {
        return new File(getFilesDir(), "dns-servers");
    }

    /** Keeps the DNS servers of the phone's current network in a file that the installer reads. */
    private void watchDns() {
        Network active = connectivity.getActiveNetwork();
        writeDns(active == null ? null : connectivity.getLinkProperties(active));
        dnsWatcher = new ConnectivityManager.NetworkCallback() {
            @Override
            public void onLinkPropertiesChanged(Network network, LinkProperties properties) {
                writeDns(properties);
            }

            @Override
            public void onLost(Network network) {
                writeDns(null);
            }
        };
        connectivity.registerDefaultNetworkCallback(dnsWatcher);
    }

    private void writeDns(LinkProperties properties) {
        StringBuilder text = new StringBuilder();
        if (properties != null) {
            for (InetAddress server : properties.getDnsServers()) {
                text.append(server.getHostAddress()).append('\n');
            }
        }
        File target = dnsFile();
        File temporary = new File(target.getPath() + ".tmp");
        try (OutputStream out = new FileOutputStream(temporary)) {
            out.write(text.toString().getBytes(StandardCharsets.UTF_8));
        } catch (IOException e) {
            return;
        }
        if (!temporary.renameTo(target)) {
            temporary.delete();
        }
    }
}
