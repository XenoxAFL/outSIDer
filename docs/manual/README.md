# outSIDer manual

`manual.html` is the source of the PDF manual (A4). Build it with Chrome or Chromium:

```bash
google-chrome --headless=new --no-pdf-header-footer --print-to-pdf=outSIDer-Manual.pdf manual.html
```

The page numbers in the table of contents are written by hand: check them after changes.
Screenshots are in `shots/` (taken from the standalone app at 1.25x); `mark.py` draws the numbered markers.
