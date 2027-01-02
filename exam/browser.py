"""Chrome or Chromium without a window, to open a page as a person does. Python alone does it, over the pipe that Chrome keeps for its own test tools."""
import fcntl, json, os, pathlib, re, select, shutil, subprocess, sys, tempfile, time

NAMES = (os.environ.get("CHROME", ""), "google-chrome", "google-chrome-stable", "chromium", "chromium-browser", "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome", "/opt/pw-browsers/chromium")
# Draws without a graphics card, so that every machine shows the same
FLAGS = ("--headless=new", "--no-sandbox", "--no-first-run", "--disable-extensions", "--disable-background-networking", "--use-angle=swiftshader", "--enable-unsafe-swiftshader", "--ignore-gpu-blocklist", "--mute-audio", "--host-resolver-rules=MAP * ~NOTFOUND", "--remote-debugging-pipe")
# Chrome reads from file 3 and writes to file 4
START = "import os, sys\nos.dup2(int(sys.argv[1]), 3)\nos.dup2(int(sys.argv[2]), 4)\nos.execv(sys.argv[3], sys.argv[3:])"


def find():
    return next((path for path in (shutil.which(name) for name in NAMES if name) if path), None)


class Gone(ValueError):
    """The page went to another one, or loaded again, before it answered."""


class Browser:
    """One window on one page. errors: what the page itself complained about. asked_for: every address that it wanted to load."""

    def __init__(self, program, wide, tall, phone=False, still=True, before=""):
        self.home, self.errors, self.asked_for, self.count, self.rest, self.session = tempfile.TemporaryDirectory(ignore_cleanup_errors=True), [], [], 0, b"", None
        (theirs_in, self.out), (self.back, theirs_out) = os.pipe(), os.pipe()
        high = [fcntl.fcntl(f, fcntl.F_DUPFD, 10) for f in (theirs_in, theirs_out)]  # out of the way of 3 and 4
        self.run = subprocess.Popen([sys.executable, "-c", START, *map(str, high), program, *FLAGS, f"--user-data-dir={self.home.name}", "about:blank"], pass_fds=high, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for f in (theirs_in, theirs_out, *high): os.close(f)
        target = next(t["targetId"] for t in self.until(lambda: self.ask("Target.getTargets")["targetInfos"], "a window") if t["type"] == "page")
        self.session = self.ask("Target.attachToTarget", targetId=target, flatten=True)["sessionId"]
        for part in ("Page", "Runtime", "Network", "Log"): self.ask(part + ".enable")
        self.ask("Emulation.setDeviceMetricsOverride", width=wide, height=tall, deviceScaleFactor=1, mobile=phone)
        if phone: self.ask("Emulation.setTouchEmulationEnabled", enabled=True)
        if still: self.ask("Emulation.setEmulatedMedia", features=[{"name": "prefers-reduced-motion", "value": "reduce"}])
        if before: self.ask("Page.addScriptToEvaluateOnNewDocument", source=before)

    def __enter__(self): return self

    def __exit__(self, *_):
        self.run.kill()
        self.run.wait()
        for f in (self.out, self.back): os.close(f)
        self.home.cleanup()

    def ask(self, what, seconds=60, **how):
        self.count += 1
        mine, text, end = self.count, {"id": self.count, "method": what, "params": how}, time.monotonic() + seconds
        if self.session: text["sessionId"] = self.session
        os.write(self.out, json.dumps(text).encode() + b"\0")
        while True:
            while b"\0" in self.rest:
                one, self.rest = self.rest.split(b"\0", 1)
                said = json.loads(one)
                if said.get("id") == mine:
                    if "error" in said: raise (Gone if re.search("navigated|context", said["error"]["message"]) else ValueError)(f"{what}: {said['error']['message']}")
                    return said["result"]
                self.heard(said.get("method"), said.get("params", {}))
            if not select.select([self.back], [], [], max(0, end - time.monotonic()))[0]: raise ValueError(f"the browser didn't answer {what} within {seconds} s")
            more = os.read(self.back, 1 << 20)
            if not more: raise ValueError("the browser stopped")
            self.rest += more

    def heard(self, what, how):
        if what == "Runtime.exceptionThrown": self.errors.append(how["exceptionDetails"].get("exception", {}).get("description") or how["exceptionDetails"]["text"])
        if what == "Runtime.consoleAPICalled" and how["type"] == "error": self.errors.append(" ".join(str(a.get("value", a.get("description"))) for a in how["args"]))
        if what == "Log.entryAdded" and how["entry"]["level"] == "error": self.errors.append(how["entry"]["text"])
        if what == "Network.requestWillBeSent": self.asked_for.append(how["request"]["url"])

    def js(self, text):
        """What this gives in the page, which can be a promise."""
        r = self.ask("Runtime.evaluate", expression=text, awaitPromise=True, returnByValue=True)
        if "exceptionDetails" in r: raise ValueError(r["exceptionDetails"].get("exception", {}).get("description", r["exceptionDetails"]["text"])[:200])
        return r["result"].get("value")

    def until(self, look, what, seconds=40):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            try:
                if found := look(): return found
            except Gone: pass
            time.sleep(0.05)
        raise ValueError(f"no {what} within {seconds} s")

    def open(self, page, hash=""):
        self.ask("Page.navigate", url=pathlib.Path(page).resolve().as_uri() + hash)

    def move(self, x, y, how="mouseMoved", **more): self.ask("Input.dispatchMouseEvent", type=how, x=x, y=y, **more)

    def click(self, x, y):
        self.move(x, y)
        for how in ("mousePressed", "mouseReleased"): self.move(x, y, how, button="left", clickCount=1)

    def key(self, name):
        for how in ("keyDown", "keyUp"): self.ask("Input.dispatchKeyEvent", type=how, key=name)
