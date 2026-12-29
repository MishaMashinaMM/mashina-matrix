"""Browser workflow regression using only original synthetic test audio."""
import math
import struct
import tempfile
import wave
from pathlib import Path
from playwright.sync_api import sync_playwright

with tempfile.TemporaryDirectory() as tmp:
    wav = Path(tmp) / "tone.wav"
    with wave.open(str(wav), "wb") as f:
        f.setparams((1, 2, 48000, 0, "NONE", "not compressed"))
        f.writeframes(b"".join(struct.pack("<h", round(12000 * math.sin(
            2 * math.pi * 220 * i / 48000))) for i in range(12000)))
    with sync_playwright() as p:
        browser = p.chromium.launch(headless=True)
        page = browser.new_page(viewport={"width": 1280, "height": 900},
                                accept_downloads=True)
        errors = []
        page.on("pageerror", lambda e: errors.append(str(e)))
        page.on("dialog", lambda d: d.accept())
        page.goto((Path(__file__).resolve().parents[2] / "studio/index.html").as_uri())
        assert page.locator(".cell").count() == 16
        page.locator(".cell").nth(5).click()
        page.locator("#kind").select_option("saw")
        page.locator("#generate").click()
        page.locator("#sample").set_input_files(str(wav))
        page.wait_for_function('!document.querySelector("#extract").disabled')
        page.locator("#detect").click()
        assert abs(float(page.locator("#hz").input_value()) - 220) < 1
        page.locator("#extract").click()
        page.locator("#play").click()
        page.wait_for_function('document.querySelector("#play").textContent==="Stop"')
        page.locator("#xy").click(position={"x": 120, "y": 100})
        page.locator("#play").click()
        with page.expect_download() as download:
            page.locator("#export").click()
        out = Path(tmp) / "A.MXT"
        download.value.save_as(out)
        page.locator("#open").set_input_files(str(out))
        page.wait_for_function('document.querySelector("#status").textContent.includes("MXT loaded")')
        with page.expect_download() as download:
            page.locator("#export").click()
        out2 = Path(tmp) / "B.MXT"
        download.value.save_as(out2)
        assert out.read_bytes() == out2.read_bytes()
        page.locator("#width").select_option("8")
        page.locator("#height").select_option("8")
        page.locator("#resize").click()
        assert page.locator(".cell").count() == 64
        page.set_viewport_size({"width": 390, "height": 844})
        assert page.evaluate("document.documentElement.scrollWidth<=innerWidth")
        assert not errors, errors
        browser.close()
print("Studio browser smoke PASS: sample extraction, audition, XY, MXT round trip, resize and mobile viewport")
