# Global Codex skills on Windows

Run under PowerShell 7 with Git and HTTPS access to GitHub. From this directory run `./Install.ps1`. The same command can be run on a second Windows computer. It fetches the exact Git revisions in manifest.json, extracts only the selected skill directories, and installs complete directories into the user Codex skills folder. The basename of each path is the skill name. All entries have user scope. No third-party installation hook runs. The script appends the marked routing section to the user AGENTS.md, honoring CODEX_HOME.

Run `./Install.ps1 -VerifyOnly` to compare the complete installed file inventory and SHA-256 hashes against fresh pinned exports and check the routing section. A mismatch stops the run and preserves local edits. To test discovery, run `python verify_discovery.py <path-to-codex.exe>` from the project in question. It queries the app server and checks all manifest names are enabled. For updates, review the upstream diff and scripts, update the pin on a branch, and move affected installed folders to a personal backup before reinstalling. Reconcile any local edits before discarding backups.

## Runtime dependencies

On NC-218 the tested notebook interpreter is `%LOCALAPPDATA%\SupraLink\tools\notebook-env\Scripts\python.exe`. To reproduce it, create a venv there with Python 3.12 and use its Python to install `nbclient==0.11.0 nbformat==5.11.1 ipykernel==7.4.0`. The browser smoke test used Playwright CLI 0.1.25 with Edge. Use the bundled `codex.exe` when the npm shim shadows it. See the [Ghidra setup](../ghidra-setup/README.md) for the separate native analysis tool and the [routing checks](../../docs/CODEX_ROUTING_CHECKS.md) for observed skill selection.

| Workflow | Dependencies |
| --- | --- |
| Git workflows and CI review | Git, GitHub CLI with authorized repository access, Python 3 for GitHub helper scripts |
| Browser testing | Node, npx, Git Bash for the wrapper, Playwright CLI and browser runtime when used |
| Notebook execution | Python environment containing nbformat, nbclient and a kernel such as ipykernel |
| SARIF triage | Existing reports, Python for the helper, jq for jq-based queries |
| Parser properties and Python profiling | Project-specific test framework and the project's Python environment |
| Parallel work | A Codex session with agent tools enabled |

## Selection decisions

Superpowers supplies evidence-driven development and review. Omitted using-superpowers because its blanket invocation requirement conflicts with lightweight routing. Omitted the brainstorming bundle after finding an external branding request and optional telemetry in its visual companion. Existing planning instructions cover brainstorming. The system skill creator and installer remain available.

Trail of Bits supplies SARIF triage, API misuse review and property-based testing. The differential-review bundle delegates exploit-scenario generation. The broader variant, fuzzing, and Trailmark bundles were outside the selected static-review and reliability workflows. Existing code-review covers differential review. Python Pro handles implementation and profiling. Debugging Wizard supplements systematic debugging for log and stack analysis.

OpenAI marks openai/skills deprecated. The notebook skill comes from openai/plugins. The official GitHub plugin provides a connector and CLI workflow; the selected standalone CI and review-comment helpers and Playwright wrapper come from the pinned older collection. This setup installs skill files only. It does not grant connector access or install plugins. No Ghidra setup is included.
