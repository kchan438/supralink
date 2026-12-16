"""Regression checks for concurrent release preparation and vehicle checks."""
import os
from pathlib import Path

from playwright.sync_api import expect, sync_playwright


def test_release_ui():
    html = (Path(__file__).resolve().parents[2] / "installer/index.html").read_text(encoding="utf-8")
    url = "http://127.0.0.1:63147/app/"
    library = {"Chart": "Bundled chart", "ChartDigest": "chart-a", "Saved": [], "Releases": []}
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch(executable_path=os.getenv("SUPRALINK_TEST_CHROMIUM"))
        page = browser.new_page()
        page.route(url, lambda route: route.fulfill(body=html, content_type="text/html"))
        page.route("**/app/offline", lambda route: route.fulfill(json=library))
        release_lookups = []
        page.route("**/app/releases", lambda route: release_lookups.append(route))
        check_result = {"State": "checked", "Message": "Compatibility check passed."}
        page.route("**/app/install", lambda route: route.fulfill(json=check_result))
        page.goto(url)
        notice = page.get_by_role("complementary", name="SupraLink is free.")
        expect(notice).to_be_visible()
        expect(notice.get_by_role("link", name="its GitHub page")).to_have_attribute(
            "href", "https://github.com/kchan438/supralink")
        expect(notice.get_by_role("link", name="supralinkgithub@gmail.com")).to_have_attribute(
            "href", "mailto:supralinkgithub@gmail.com?subject=SupraLink%20was%20sold%20to%20me")
        client = page.get_by_role("link", name="Bavarian SSH Client for Windows")
        expect(client).to_be_visible()
        expect(client).to_have_attribute("href", "https://ssh.bavarian-aa.uk/")
        expect(page.locator(".vehicle ol li")).to_contain_text(
            ["wired ENET", "Bavarian SSH Client", "Check compatibility"])
        expect(page.locator(".vehicle ol li").nth(1)).to_contain_text("Enable SSH")
        check = page.locator("#check")
        install = page.locator("#install")
        expect(page.locator("#downloadStatus")).to_have_text("Checking GitHub Releases…")
        check.click()
        expect(install).to_be_enabled()

        library["Releases"] = [{"ID": "1", "Tag": "new-dashboard"}]
        release_lookups.pop().fulfill(json=library)
        expect(page.locator("#refresh")).to_be_enabled()
        expect(page.locator("#release")).to_have_value("")
        expect(install).to_be_enabled()

        chart_response = {**library, "ChartError": "Refresh failed"}
        page.route("**/app/chart", lambda route: route.fulfill(json=chart_response))
        update = page.locator("#update")
        update.click()
        expect(page.locator("#chartMessage")).to_have_text("Refresh failed")
        expect(install).to_be_enabled()

        chart_response.update(ChartError="", ChartResult="Chart updated", ChartDigest="chart-b")
        update.click()
        expect(page.locator("#chartMessage")).to_have_text("Chart updated")
        expect(install).to_be_disabled()

        # An older, in-flight check cannot grant approval after the chart changes.
        checks = []
        page.route("**/app/install", lambda route: checks.append(route))
        check.click()
        chart_response["ChartDigest"] = "chart-c"
        update.click()
        expect(update).to_be_enabled()
        checks.pop().fulfill(json=check_result)
        expect(check).to_be_enabled()
        expect(install).to_be_disabled()
        # The chart can finish updating between an install request and a
        # nonterminal trust/password response. That prompt must not authorize a retry.
        charts = []
        page.route("**/app/chart", lambda route: charts.append(route))
        dialog = page.locator("#operation")

        def begin_install():
            check.click()
            checks.pop().fulfill(json=check_result)
            expect(install).to_be_enabled()
            update.click()
            install.click()
            page.locator("#next").click()
            page.locator("#next").click()
            expect(page.locator("#meter")).to_be_visible()

        begin_install()
        chart_response["ChartDigest"] = "chart-d"
        charts.pop().fulfill(json=chart_response)
        expect(update).to_be_enabled()
        checks.pop().fulfill(json={"State": "trust", "Head": "fixture", "Fingerprint": "example"})
        expect(dialog).to_be_hidden()
        expect(page.locator("#vehicleStatus")).to_contain_text("Check compatibility again")
        expect(install).to_be_disabled()

        # A late catalog or chart response must preserve the installation
        # receipt, including the only displayed copy of the backup path.
        begin_install()
        receipt = "SupraLink installed. Save your backup path: fixture/GaugeDeck-example"
        checks.pop().fulfill(json={"State": "installed", "Message": receipt})
        expect(dialog).to_be_hidden()
        chart_response.update(ChartDigest="chart-e", Message="Download the offline files again for v2.")
        charts.pop().fulfill(json=chart_response)
        expect(update).to_be_enabled()
        expect(page.locator("#restart")).to_be_visible()
        expect(page.locator("#vehicleStatus")).to_have_text(receipt)
        expect(page.locator("#downloadStatus")).to_have_text(chart_response["Message"])
        browser.close()


def test_cached_payload_without_archive():
    html = (Path(__file__).resolve().parents[2] / "installer/index.html").read_text()
    url = "http://127.0.0.1:63147/app/"
    library = {
        "Chart": "Bundled chart",
        "ChartDigest": "chart-a",
        "Saved": [
            {"ID": "1", "Tag": "prepared-only"},
            {"ID": "2", "Tag": "with-archive", "ArchivePath": "/fixture/SupraLink-Dashboard.zip"},
        ],
        "Releases": [],
        "PreferredID": "1",
    }
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch(executable_path=os.getenv("SUPRALINK_TEST_CHROMIUM"))
        page = browser.new_page()
        page.route(url, lambda route: route.fulfill(body=html, content_type="text/html"))
        page.route("**/app/offline", lambda route: route.fulfill(json=library))
        checks = []

        def check_vehicle(route):
            checks.append(route.request.post_data_json)
            route.fulfill(json={"State": "checked", "Message": "Compatibility check passed."})

        page.route("**/app/install", check_vehicle)
        page.goto(url)
        expect(page.locator("#release")).to_have_value("1")
        expect(page.locator("#ready")).to_be_visible()
        expect(page.locator("#savedFile")).to_be_hidden()
        page.locator("#check").click()
        expect(page.locator("#install")).to_be_enabled()
        assert checks[0]["DownloadID"] == "1"

        page.locator("#release").select_option("2")
        expect(page.locator("#ready")).to_be_visible()
        expect(page.locator("#savedFile")).to_be_visible()
        expect(page.locator("#filename")).to_have_text(library["Saved"][1]["ArchivePath"])
        browser.close()


if __name__ == "__main__":
    test_release_ui()
    test_cached_payload_without_archive()
