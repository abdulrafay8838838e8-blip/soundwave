#!/usr/bin/env python3
"""tools/deployment_guide.html -> documentation/SOUNDWAVE Deployment Guide.pdf (needs playwright, Chrome and frontend/node_modules)."""
import pathlib
from playwright.sync_api import sync_playwright
R = pathlib.Path(__file__).resolve().parent.parent
with sync_playwright() as p:
    b = p.chromium.launch(executable_path="/usr/bin/google-chrome", args=["--no-sandbox"]); g = b.new_page(); g.goto((R / "tools/deployment_guide.html").as_uri()); g.evaluate("document.fonts.ready")
    g.pdf(path=str(R / "documentation/SOUNDWAVE Deployment Guide.pdf"), prefer_css_page_size=True, print_background=True, display_header_footer=True, header_template="<span></span>", footer_template='<div style="font:8pt sans-serif;color:#6b6477;width:100%;text-align:center"><span class="pageNumber"></span> of <span class="totalPages"></span></div>'); b.close()
