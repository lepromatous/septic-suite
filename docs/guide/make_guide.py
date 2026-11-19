"""Builds docs/Septic-Suite-Walkthrough.pdf, the guide for people who use the
plugins rather than build them.

    pip install reportlab
    python3 docs/guide/make_guide.py docs/Septic-Suite-Walkthrough.pdf docs/images

Uses the Carlito font (metric-compatible with Calibri). On Linux it ships in
fonts-crosextra-carlito; on a Mac, download it from Google Fonts and point
SEPTIC_FONTS at the folder holding the .ttf files. The version printed in the
guide is read from CMakeLists.txt.
"""

import os
import random
import re
import sys
from pathlib import Path

from reportlab.lib import colors
from reportlab.lib.enums import TA_CENTER
from reportlab.lib.pagesizes import letter
from reportlab.lib.styles import ParagraphStyle
from reportlab.lib.units import inch
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import (BaseDocTemplate, CondPageBreak, Flowable, Frame, KeepTogether, NextPageTemplate,
                                PageBreak, PageTemplate, Paragraph, Spacer, Table, TableStyle)

OUT = sys.argv[1]
IMAGES = sys.argv[2]

FONTS = os.path.join(os.environ.get("SEPTIC_FONTS", "/usr/share/fonts/truetype/crosextra"), "")
VERSION = re.search(r"project\(SEPTIC_SUITE VERSION ([0-9.]+)",
                    (Path(__file__).resolve().parents[2] / "CMakeLists.txt").read_text()).group(1)
DMG = f"Septic-Suite-{VERSION}.dmg"
GUIDE = "Septic Suite Walkthrough.pdf"
pdfmetrics.registerFont(TTFont("Body", FONTS + "Carlito-Regular.ttf"))
pdfmetrics.registerFont(TTFont("Body-Bold", FONTS + "Carlito-Bold.ttf"))
pdfmetrics.registerFont(TTFont("Body-Italic", FONTS + "Carlito-Italic.ttf"))
pdfmetrics.registerFont(TTFont("Body-BoldItalic", FONTS + "Carlito-BoldItalic.ttf"))
pdfmetrics.registerFontFamily("Body", normal="Body", bold="Body-Bold", italic="Body-Italic", boldItalic="Body-BoldItalic")

# Suite palette.
NIGHT = colors.HexColor("#0a0b08")
PANEL = colors.HexColor("#15160f")
BILE = colors.HexColor("#9fbf2a")
TOXIC = colors.HexColor("#cde64e")
RUST = colors.HexColor("#b4521f")
BONE = colors.HexColor("#ddd3b6")
INK = colors.HexColor("#1d1e18")
MUTED = colors.HexColor("#6b675a")
RULE = colors.HexColor("#d9d2bd")
TINT = colors.HexColor("#f4f1e7")
DEEP_BILE = colors.HexColor("#5d7414")

PAGE_W, PAGE_H = letter
MARGIN = 0.8 * inch

styles = {
    "body": ParagraphStyle("body", fontName="Body", fontSize=10.5, leading=14.5, textColor=INK, spaceAfter=7),
    "lead": ParagraphStyle("lead", fontName="Body", fontSize=12.5, leading=17, textColor=INK, spaceAfter=10),
    "h1": ParagraphStyle("h1", fontName="Body-Bold", fontSize=25, leading=29, textColor=INK, spaceAfter=4),
    "kicker": ParagraphStyle("kicker", fontName="Body-Bold", fontSize=9.5, leading=12, textColor=RUST, spaceAfter=2),
    "h2": ParagraphStyle("h2", fontName="Body-Bold", fontSize=15.5, leading=19, textColor=INK, spaceBefore=12, spaceAfter=5),
    "h3": ParagraphStyle("h3", fontName="Body-Bold", fontSize=12, leading=15, textColor=DEEP_BILE, spaceBefore=8, spaceAfter=3),
    "step": ParagraphStyle("step", fontName="Body", fontSize=10.5, leading=14.5, textColor=INK, leftIndent=0),
    "cell": ParagraphStyle("cell", fontName="Body", fontSize=9.5, leading=12.5, textColor=INK),
    "cellBold": ParagraphStyle("cellBold", fontName="Body-Bold", fontSize=9.5, leading=12.5, textColor=INK),
    "head": ParagraphStyle("head", fontName="Body-Bold", fontSize=9, leading=11, textColor=BONE),
    "note": ParagraphStyle("note", fontName="Body", fontSize=10, leading=13.5, textColor=INK),
    "caption": ParagraphStyle("caption", fontName="Body-Italic", fontSize=9, leading=12, textColor=MUTED, alignment=TA_CENTER, spaceAfter=8),
    "toc": ParagraphStyle("toc", fontName="Body", fontSize=12, leading=21, textColor=INK),
}


def P(text, style="body"):
    return Paragraph(text, styles[style])


def menu(*parts):
    return " <font color='#b4521f'>›</font> ".join(f"<b>{p}</b>" for p in parts)


# ------------------------------------------------------------------ flowables

class Callout(Flowable):
    """A tinted box with a coloured bar: tips and warnings."""

    def __init__(self, title, text, colour=BILE, width=PAGE_W - 2 * MARGIN):
        super().__init__()
        self.title, self.colour, self.width = title, colour, width
        self.body = Paragraph(f"<b>{title}</b>&nbsp;&nbsp;{text}", styles["note"])

    def wrap(self, aw, ah):
        _, h = self.body.wrap(self.width - 26, ah)
        self.height = h + 16
        return self.width, self.height

    def draw(self):
        c = self.canv
        c.setFillColor(TINT)
        c.roundRect(0, 0, self.width, self.height, 4, stroke=0, fill=1)
        c.setFillColor(self.colour)
        c.rect(0, 0, 4, self.height, stroke=0, fill=1)
        self.body.drawOn(c, 16, 8)


class Steps(Flowable):
    """Numbered steps with round badges."""

    def __init__(self, items, width=PAGE_W - 2 * MARGIN):
        super().__init__()
        self.items = [Paragraph(t, styles["step"]) for t in items]
        self.width = width

    def wrap(self, aw, ah):
        self.heights = [p.wrap(self.width - 34, ah)[1] for p in self.items]
        self.height = sum(h + 9 for h in self.heights)
        return self.width, self.height

    def draw(self):
        c = self.canv
        y = self.height
        for i, (p, h) in enumerate(zip(self.items, self.heights), 1):
            y -= h
            c.setFillColor(RUST)
            c.circle(10, y + h - 7, 9, stroke=0, fill=1)
            c.setFillColor(colors.white)
            c.setFont("Body-Bold", 10)
            c.drawCentredString(10, y + h - 10.5, str(i))
            p.drawOn(c, 30, y)
            y -= 9


class Annotated(Flowable):
    """A screenshot with numbered markers placed in the plugin's own pixel
    coordinates."""

    def __init__(self, path, size, markers, width=PAGE_W - 2 * MARGIN):
        super().__init__()
        self.path, (self.pw, self.ph), self.markers = path, size, markers
        self.width = width
        self.height = width * self.ph / self.pw

    def wrap(self, aw, ah):
        return self.width, self.height + 4

    def draw(self):
        c = self.canv
        c.drawImage(self.path, 0, 4, self.width, self.height)
        s = self.width / self.pw
        for number, (x, y) in self.markers.items():
            cx, cy = x * s, 4 + self.height - y * s
            c.setFillColor(colors.black)
            c.setFillAlpha(0.35)
            c.circle(cx + 1, cy - 1.5, 10.5, stroke=0, fill=1)
            c.setFillAlpha(1)
            c.setFillColor(TOXIC)
            c.setStrokeColor(NIGHT)
            c.setLineWidth(1.5)
            c.circle(cx, cy, 10, stroke=1, fill=1)
            c.setFillColor(NIGHT)
            c.setFont("Body-Bold", 11)
            c.drawCentredString(cx, cy - 3.8, str(number))


def table(rows, widths, header=True, first_bold=True):
    data = []
    for r, row in enumerate(rows):
        cells = []
        for col, value in enumerate(row):
            if r == 0 and header:
                cells.append(Paragraph(value.upper(), styles["head"]))
            elif col == 0 and first_bold:
                cells.append(Paragraph(value, styles["cellBold"]))
            else:
                cells.append(Paragraph(value, styles["cell"]))
        data.append(cells)
    t = Table(data, colWidths=widths, repeatRows=1 if header else 0)
    style = [
        ("VALIGN", (0, 0), (-1, -1), "TOP"),
        ("TOPPADDING", (0, 0), (-1, -1), 5),
        ("BOTTOMPADDING", (0, 0), (-1, -1), 5),
        ("LEFTPADDING", (0, 0), (-1, -1), 7),
        ("RIGHTPADDING", (0, 0), (-1, -1), 7),
        ("LINEBELOW", (0, 0), (-1, -1), 0.5, RULE),
    ]
    if header:
        style += [("BACKGROUND", (0, 0), (-1, 0), INK)]
    for r in range(1 if header else 0, len(rows)):
        if (r % 2 == 0) == header:
            style.append(("BACKGROUND", (0, r), (-1, r), TINT))
    t.setStyle(TableStyle(style))
    return t


def section(kicker, title, lead=None):
    items = [P(kicker.upper(), "kicker"), P(title, "h1")]
    if lead:
        items.append(P(lead, "lead"))
    return items


# ------------------------------------------------------------------ page art

def draw_logo(c, x, y, size, subtitle=None):
    """SEPTIC with drips, like the plugin header."""
    c.saveState()
    c.setFont("Body-Bold", size)
    width = c.stringWidth("SEPTIC", "Body-Bold", size)
    c.setFillColor(colors.black)
    c.setFillAlpha(0.6)
    c.drawString(x + 3, y - 4, "SEPTIC")
    c.setFillAlpha(1)
    rng = random.Random(666)
    for _ in range(11):
        dx = x + 6 + rng.random() * (width - 12)
        w = 3 + rng.random() * 5
        length = size * (0.10 + rng.random() * 0.28)
        c.setFillColor(BILE)
        c.roundRect(dx, y - length, w, length + 4, w / 2, stroke=0, fill=1)
        c.circle(dx + w / 2, y - length, w * 0.85, stroke=0, fill=1)
    c.setFillColor(TOXIC)
    c.drawString(x, y, "SEPTIC")
    if subtitle:
        c.setFillColor(RUST)
        c.setFont("Body-Bold", size * 0.36)
        c.drawString(x + width + 12, y + size * 0.18, subtitle)
    c.restoreState()


def grime(c, x0, y0, w, h, seed, density=0.0012):
    rng = random.Random(seed)
    c.saveState()
    for _ in range(9):
        r = rng.random() * max(w, h) * 0.35 + 40
        c.setFillColor(RUST if rng.random() < 0.5 else BILE)
        c.setFillAlpha(0.05 + rng.random() * 0.05)
        c.ellipse(x0 + rng.random() * w - r, y0 + rng.random() * h - r * 0.7, x0 + rng.random() * w + r, y0 + rng.random() * h + r * 0.7, stroke=0, fill=1)
    for _ in range(int(w * h * density)):
        c.setFillColor(BONE if rng.random() < 0.5 else colors.black)
        c.setFillAlpha(rng.random() * 0.15)
        s = rng.random() * 1.4 + 0.3
        c.circle(x0 + rng.random() * w, y0 + rng.random() * h, s, stroke=0, fill=1)
    c.restoreState()


def cover(c, doc):
    c.saveState()
    c.setFillColor(NIGHT)
    c.rect(0, 0, PAGE_W, PAGE_H, stroke=0, fill=1)
    grime(c, 0, 0, PAGE_W, PAGE_H, 7)
    draw_logo(c, MARGIN, PAGE_H - 2.35 * inch, 92, "SUITE")
    c.setFillColor(BONE)
    c.setFont("Body", 17)
    c.drawString(MARGIN, PAGE_H - 3.3 * inch, "Extreme-gain guitar and vocal processing")
    c.drawString(MARGIN, PAGE_H - 3.3 * inch - 22, "for death metal, black metal, sludge and crust punk.")

    img_w = PAGE_W - 2 * MARGIN
    img_h = img_w * 720 / 1180
    y = PAGE_H - 3.95 * inch - img_h
    c.setStrokeColor(RUST)
    c.setLineWidth(1.2)
    c.drawImage(f"{IMAGES}/septic-rig.png", MARGIN, y, img_w, img_h)
    c.rect(MARGIN, y, img_w, img_h, stroke=1, fill=0)

    c.setFillColor(RUST)
    c.rect(MARGIN, 1.35 * inch, 40, 3, stroke=0, fill=1)
    c.setFillColor(BONE)
    c.setFont("Body-Bold", 15)
    c.drawString(MARGIN, 1.05 * inch, "Walkthrough and user guide")
    c.setFillColor(colors.HexColor("#8a8470"))
    c.setFont("Body", 11)
    c.drawString(MARGIN, 0.8 * inch, f"Septic Rig and Septic Throat  ·  Version {VERSION}  ·  For Logic Pro on macOS")
    c.restoreState()


def page(c, doc):
    c.saveState()
    c.setFillColor(NIGHT)
    c.rect(0, PAGE_H - 0.42 * inch, PAGE_W, 0.42 * inch, stroke=0, fill=1)
    c.setFillColor(TOXIC)
    c.setFont("Body-Bold", 10)
    c.drawString(MARGIN, PAGE_H - 0.27 * inch, "SEPTIC SUITE")
    c.setFillColor(BONE)
    c.setFont("Body", 9.5)
    c.drawRightString(PAGE_W - MARGIN, PAGE_H - 0.27 * inch, "Walkthrough and user guide")
    c.setFillColor(RUST)
    c.rect(0, PAGE_H - 0.45 * inch, PAGE_W, 0.03 * inch, stroke=0, fill=1)
    c.setFillColor(MUTED)
    c.setFont("Body", 9)
    c.drawRightString(PAGE_W - MARGIN, 0.5 * inch, str(doc.page))
    c.drawString(MARGIN, 0.5 * inch, "For household use. Not for redistribution.")
    c.restoreState()


# ------------------------------------------------------------------ content

W = PAGE_W - 2 * MARGIN
story = [NextPageTemplate("body"), PageBreak()]

# Contents and overview.
story += section("Start here", "What you've got")
story.append(P(
    "Septic Suite is two effects plugins for recording and playing through Logic Pro on a Mac. "
    "They are tuned for low-tuned guitars and extreme vocals: think death metal, black metal, sludge, doom and "
    "crust punk.", "lead"))
story.append(table([
    ["", "Septic Rig", "Septic Throat"],
    ["What it's for", "Guitar (bass works too)", "Vocals"],
    ["What's inside", "Noise gate, the Rot pedal, a three-channel amp, real amp and pedal captures from TONE3000, "
     "speaker cabinets, EQ, echo and reverb",
     "Clean-up filters, gate, compressor, de-esser, pitch-shifted voices, throat distortion, crusher, doubler, echo and reverb"],
    ["Presets", "11", "6"],
    ["Works in", "Logic Pro and GarageBand (Audio Unit), other DAWs (VST3), or on its own (standalone app)",
     "Same"],
], [1.3 * inch, (W - 1.3 * inch) / 2, (W - 1.3 * inch) / 2]))
story.append(Spacer(1, 14))
story.append(P("In this guide", "h2"))
toc = [
    ("1", "Installing", "Getting the plugins onto your Mac"),
    ("2", "Setting up Logic Pro", "A track, the plugin, presets and levels"),
    ("3", "Septic Rig", "A tour of every control, recipes for each style, and captures from TONE3000"),
    ("4", "Septic Throat", "A tour of every control, and recipes for growls, squeals and shouts"),
    ("5", "Troubleshooting", "When something doesn't show up or doesn't sound right"),
    ("6", "Quick reference", "Every control on one page per plugin"),
    ("A", "Appendix", "For whoever builds the installer"),
]
story.append(table([[n, f"<b>{t}</b>", d] for n, t, d in toc], [0.4 * inch, 1.9 * inch, W - 2.3 * inch], header=False))
story.append(Spacer(1, 12))
story.append(Callout("You'll need:", "a Mac running macOS 11 (Big Sur) or later, Apple silicon or Intel; Logic Pro; and "
                     "an audio interface to plug your guitar or microphone into. Headphones or monitors, obviously."))

# 1. Installing.
story += [PageBreak()]
story += section("Section 1", "Installing", f"Everything comes in one file: <b>{DMG}</b>. "
                 "It holds the installer, this guide, a read-me, and an uninstaller.")
story.append(Steps([
    f"Double-click <b>{DMG}</b>. A window opens showing <b>Install Septic Suite.pkg</b>, "
    f"<b>{GUIDE}</b>, <b>Read Me.txt</b> and <b>Uninstall Septic Suite.command</b>.",
    "Double-click <b>Install Septic Suite.pkg</b> and click <b>Continue</b> through the introduction.",
    "Click <b>Customize</b> if you only want some of it. <b>Audio Units</b> is the part Logic Pro needs. "
    "<b>VST3</b> is for other DAWs such as Ableton Live or Reaper. <b>Standalone apps</b> lets you play "
    "through the plugins without opening a DAW.",
    "Click <b>Install</b> and enter your Mac password when asked. That's it.",
    "If Logic Pro was open, quit it and open it again.",
]))
story.append(Spacer(1, 8))
story.append(P("If macOS refuses to open the installer", "h2"))
story.append(P(
    "If the installer wasn't notarized by Apple, macOS may say it can't check it for malicious software. "
    "It's safe; macOS just doesn't know who made it. To allow it:"))
story.append(table([
    ["macOS version", "What to do"],
    ["macOS 15 Sequoia and later", "Try to open the installer once and click <b>Done</b>. Then open "
     + menu("System Settings", "Privacy &amp; Security") + ", scroll down to <b>Security</b>, and click "
     "<b>Open Anyway</b> next to the message about Install Septic Suite.pkg. Confirm with your password."],
    ["macOS 11 to 14", "Right-click (or Control-click) <b>Install Septic Suite.pkg</b>, choose <b>Open</b>, "
     "then click <b>Open</b> again in the warning."],
], [1.8 * inch, W - 1.8 * inch]))
story.append(Spacer(1, 10))
story.append(P("Where things go", "h2"))
story.append(table([
    ["Part", "Installed to"],
    ["Audio Units", "/Library/Audio/Plug-Ins/Components"],
    ["VST3", "/Library/Audio/Plug-Ins/VST3"],
    ["Standalone apps", "Applications › Septic Suite"],
    ["This guide", f"Applications › Septic Suite › {GUIDE}"],
    ["Your saved presets", "~/Library/Application Support/Septic Suite (created the first time you save one)"],
], [1.8 * inch, W - 1.8 * inch]))
story.append(Spacer(1, 10))
story.append(P("Removing it", "h2"))
story.append(P(
    "Open the disk image again and double-click <b>Uninstall Septic Suite.command</b>. Terminal opens and asks you to "
    "confirm and enter your password. Your saved presets are kept, in case you reinstall."))

# 2. Logic setup.
story += [PageBreak()]
story += section("Section 2", "Setting up Logic Pro", "Five minutes, once. After that you just load a preset and play.")
story.append(P("Make a track", "h2"))
story.append(Steps([
    "Plug your guitar (or mic) into your audio interface. Use an instrument (Hi-Z) input for guitar.",
    "In Logic, choose " + menu("Track", "New Tracks…") + ", pick <b>Audio</b>, set <b>Input</b> to the "
    "interface input you're plugged into, and click <b>Create</b>. Mono is right for one guitar or one mic.",
    "Turn on the track's <b>Input Monitoring</b> button (the small <b>I</b> button in the track header) so you can "
    "hear yourself through the plugin while you play.",
    "For playing in real time, set " + menu("Logic Pro", "Settings", "Audio") + " › <b>I/O Buffer Size</b> to "
    "<b>64</b> or <b>128</b>. Lower feels tighter but works the computer harder.",
]))
story.append(P("Load the plugin", "h2"))
story.append(Steps([
    "Open the track's channel strip (press <b>X</b> for the Mixer, or look at the left-hand inspector).",
    "Click an empty <b>Audio FX</b> slot and choose " + menu("Audio Units", "Septic Audio", "Septic Rig") +
    " (or <b>Septic Throat</b>). On a mono track, pick the <b>Mono › Stereo</b> version: both plugins "
    "put out stereo echoes and reverb.",
    "The plugin window opens. Pick a preset from the menu at the top (or use the <b>&lt;</b> and <b>&gt;</b> "
    "arrows) and play.",
]))
story.append(Spacer(1, 6))
story.append(Callout("Presets two ways.", "The menu in the plugin's header lists the factory presets and your own. "
                     "The factory presets also appear in Logic's preset menu at the top of the plugin window, so they "
                     "can be saved with a Logic patch."))
story.append(Spacer(1, 6))
story.append(P("Set your level (this matters)", "h2"))
story.append(P(
    "Amp simulators respond to how hard you hit them, just like real amps. Septic Rig is tuned for a guitar that "
    "peaks around <b>−12 to −6 dB</b>. Watch the <b>IN</b> meter at the top right of the plugin while you play hard:"))
story.append(table([
    ["IN meter while you dig in", "What to do"],
    ["Barely moves (below about a quarter)", "Turn up the gain on your audio interface, or raise <b>Input</b> in the Levels section."],
    ["Mostly in the top half, never hitting the top", "Right where it should be."],
    ["The top marker turns red", "Turn the interface down. Clipping the interface sounds like broken glass, and no plugin can fix it."],
], [2.6 * inch, W - 2.6 * inch]))
story.append(Spacer(1, 6))
story.append(P(
    "Use the <b>Output</b> knob (Levels section) to match the plugin to the rest of your mix. The OUT meter shows the result."))
story.append(Callout("Record clean, decide later.", "Logic records what comes <i>in</i> to the track, before the "
                     "plugin. That means you can change amp, preset or anything else after the take. "
                     "Commit to a tone when the song's done, not before.", RUST))

# 3. Septic Rig tour.
story += [PageBreak()]
story += section("Section 3", "Septic Rig", "Your guitar runs through the panels in order: gate, pedal, amp, cabinet, "
                 "EQ, then echo and reverb. Each numbered panel is explained below.")
rig_markers = {1: (628, 46), 2: (12, 104), 3: (192, 104), 4: (532, 104), 5: (12, 414), 6: (332, 414),
               7: (632, 414), 8: (814, 414), 9: (996, 414)}
story.append(Annotated(f"{IMAGES}/septic-rig.png", (1180, 720), rig_markers))
story.append(P("Septic Rig with the Morbid Dirge preset loaded.", "caption"))
story.append(table([
    ["#", "Panel", "In one line"],
    ["1", "Header", "Presets (&lt; and &gt; to step, SAVE to keep your own, DEL to delete yours) and the IN/OUT meters."],
    ["2", "Gate", "Silences the hiss and hum between riffs, so stops are dead stops."],
    ["3", "Rot", "The pedal in front of the amp: boost, chainsaw or fuzz, plus the Tight low-cut and a sub octave."],
    ["4", "Amp", "Three channels (Sludge, Death, Crust) and the knobs every amp has."],
    ["5", "Cab", "The speaker cabinet. Choose one of four, or load your own impulse response."],
    ["6", "EQ", "Five sliders for finishing the tone: Thump, Mud, Gut, Bite, Fizz."],
    ["7", "Drip", "A dark echo. Off until you switch it on."],
    ["8", "Sewer", "A dark reverb. Off until you switch it on."],
    ["9", "Levels", "Input and Output volume."],
], [0.35 * inch, 0.9 * inch, W - 1.25 * inch], first_bold=False))

story += [PageBreak()]
story.append(P("Using the controls", "h2"))
story.append(table([
    ["To…", "Do this"],
    ["Turn a knob", "Click and drag up (more) or down (less)."],
    ["Reset a knob to its default", "Double-click it."],
    ["Switch a section on or off", "Click its <b>ON</b> light, top right of the panel. Lit green means on."],
    ["Pick an amp channel or pedal mode", "Click its button. The lit button is the one in use."],
    ["Make the window bigger", "Drag the bottom-right corner."],
], [2.2 * inch, W - 2.2 * inch]))
story.append(P("2  Gate", "h3"))
story.append(P(
    "High gain amplifies everything, including the noise your guitar makes when you're not playing. The gate "
    "listens to your clean guitar and shuts the sound off the moment you stop."))
story.append(table([
    ["Control", "What it does", "Start at"],
    ["ON", "Gate in or out.", "On"],
    ["Threshold", "How quiet the guitar must get before the gate shuts. Raise it (toward −40) if noise leaks "
     "through; lower it (toward −70) if quiet notes or fades get chopped.", "−58 dB"],
    ["Release", "How fast it shuts. 20–40 ms for machine-gun staccato; 80–200 ms so sustained chords fade naturally.",
     "45 ms"],
], [0.9 * inch, W - 1.7 * inch, 0.8 * inch]))
story.append(P("3  Rot (the pedal)", "h3"))
story.append(P("The pedal in front of the amp. Choose a mode with the five buttons:"))
story.append(table([
    ["Mode", "Sound", "Use it for"],
    ["Off", "No pedal. (Tight and Sub still work.)", "Amp alone"],
    ["Tight", "A clean-ish boost that pushes the amp harder and trims flabby lows. Set Drive low and Level high.",
     "Modern death metal, slam, tech death"],
    ["Chainsaw", "The Swedish death metal sound: a buzzsaw pedal with every knob on full. Best into the <b>Crust</b> "
     "channel with amp Gain around 3–5.", "Entombed- and Dismember-style tones, HM-2 worship"],
    ["Filth", "A starved, sputtering fuzz that spits and gates itself as notes die.", "Sludge, crust, d-beat"],
    ["Capture", "A real pedal, captured: load one from TONE3000 or a .nam file (see 'Captures and TONE3000').",
     "A real HM-2, Rat, Tube Screamer..."],
], [0.85 * inch, W - 2.75 * inch, 1.9 * inch]))
story.append(Spacer(1, 4))
story.append(table([
    ["Control", "What it does", "Start at"],
    ["Drive", "How much the pedal distorts. In Tight mode, keep it low.", "1.5"],
    ["Tone", "Darker (left) to brighter (right).", "5"],
    ["Level", "How hard the pedal hits the amp.", "+6 dB"],
    ["Tight", "Cuts low end <i>before</i> the distortion. The single most important knob for low tunings: "
     "90–150 Hz keeps palm mutes punchy; 35–60 Hz lets sludge stay huge.", "90 Hz"],
    ["Sub", "Adds a growl one octave below what you play. Works best on single notes and power-chord roots.", "0%"],
], [0.9 * inch, W - 1.7 * inch, 0.8 * inch]))

story.append(CondPageBreak(2.2 * inch))
story.append(P("4  Amp", "h3"))
story.append(table([
    ["Channel", "Character"],
    ["Sludge", "Thick, loose and saggy. Chords bloom and fur up; the low end is massive. Doom, sludge, stoner."],
    ["Death", "Tight and articulate with enormous gain. Palm mutes stay punchy even in drop A. Death metal, slam, "
     "grind."],
    ["Crust", "Raw, ragged and mid-forward, with the edges left on. Crust, d-beat, punk, and the Chainsaw pedal."],
    ["Capture", "A real amp, captured with Neural Amp Modeler. Load one from TONE3000 or a .nam file "
     "(see 'Captures and TONE3000')."],
], [0.9 * inch, W - 0.9 * inch]))
story.append(Spacer(1, 4))
story.append(table([
    ["Control", "What it does", "Start at"],
    ["Gain", "How distorted the amp is.", "7"],
    ["Bass, Mid, Treble", "Tone controls. Mid matters most for cutting through a band: scooping it sounds huge "
     "alone and disappears in a mix.", "5.5 / 5 / 6"],
    ["Presence", "Upper bite and pick attack.", "5.5"],
    ["Depth", "Low-end thump from the speakers. Turn down if chugs get boomy.", "5"],
    ["Master", "How hard the power section is driven: more compression and grind.", "5"],
    ["Sag", "How much the amp 'gives' when you hit it. More sag feels spongier and blooms more.", "4"],
], [1.2 * inch, W - 2.1 * inch, 0.9 * inch]))
story.append(CondPageBreak(2.4 * inch))
story.append(P("5  Cab", "h3"))
story.append(table([
    ["Cabinet", "Sound"],
    ["4x12 Cesspool", "Modern and tight, with an aggressive upper-mid edge. The default for death metal."],
    ["4x12 Bog", "Vintage and warmer, with a softer top. Great with Chainsaw and Crust."],
    ["2x12 Gutter", "Open-backed, raw and mid-forward; cuts through in a crust or black metal mix."],
    ["1x15 Tar Pit", "Deep and round with a softer top. Doom and sludge."],
    ["User IR", "A cabinet impulse response: from TONE3000 (<b>TONE3000</b> on the Cab card) or a WAV or AIFF file "
     "(<b>FILE...</b>). Loading one switches the Cab to it."],
], [1.2 * inch, W - 1.2 * inch]))
story.append(Spacer(1, 4))
story.append(table([
    ["Control", "What it does", "Start at"],
    ["ON", "Turn the cabinet off only when you send the sound to a real speaker cabinet.", "On"],
    ["Mic", "Left for an off-axis microphone (darker), right for on-axis (brighter).", "0"],
    ["Low Cut, High Cut", "Trim rumble below and fizz above.", "45 Hz / 11 kHz"],
], [1.2 * inch, W - 2.2 * inch, 1.0 * inch]))

story.append(CondPageBreak(2.6 * inch))
story.append(P("6  EQ", "h3"))
story.append(P("Five sliders, each ±12 dB, placed where low-tuned guitars need help. Double-click a slider to reset it."))
story.append(table([
    ["Slider", "Where", "Push it up for…", "Pull it down for…"],
    ["Thump", "85 Hz", "Chest-hitting chugs", "Boom and flub"],
    ["Mud", "260 Hz", "Warmth on thin tones", "Clarity; low tunings almost always want a little cut here"],
    ["Gut", "750 Hz", "Cutting through drums and bass", "A scooped, solo-guitar sound"],
    ["Bite", "2.6 kHz", "Pick attack and definition", "Harshness"],
    ["Fizz", "6 kHz", "Air", "Buzz and sizzle"],
], [0.8 * inch, 0.7 * inch, (W - 1.5 * inch) / 2, (W - 1.5 * inch) / 2]))
story.append(CondPageBreak(2.2 * inch))
story.append(P("7  Drip (echo)  and  8  Sewer (reverb)", "h3"))
story.append(P(
    "Both are off until you click their <b>ON</b> lights. They're dark on purpose, so they sit behind a heavy "
    "guitar instead of washing it out."))
story.append(table([
    ["Control", "Drip (echo)", "Sewer (reverb)"],
    ["First knob", "<b>Time</b>: 40–1500 ms between repeats (start at 420 ms)", "<b>Size</b>: small room to cavern (60%)"],
    ["Second knob", "<b>Repeats</b>: how many echoes (30%)", "<b>Pre-delay</b>: a gap before the reverb starts, "
     "which keeps the attack clear (25 ms)"],
    ["Third knob", "<b>Mix</b>: how loud the echoes are (20%)", "<b>Mix</b>: how wet (15%)"],
], [1.0 * inch, (W - 1.0 * inch) / 2, (W - 1.0 * inch) / 2]))
story.append(P("9  Levels", "h3"))
story.append(P("<b>Input</b> trims what goes in (see 'Set your level' in Section 2). <b>Output</b> sets the volume "
               "that comes out (default −6 dB). A safety limiter stops the output from ever clipping."))

story.append(CondPageBreak(4.8 * inch))
story.append(P("Factory presets", "h2"))
story.append(table([
    ["Preset", "Style", "Built from"],
    ["Morbid Dirge", "Old-school death metal", "Tight boost into Death, mids left in, 4x12 Cesspool"],
    ["Stockholm Sewer", "Swedish death metal", "Chainsaw dimed into Crust at low gain, 4x12 Cesspool"],
    ["Swamp Crawl", "Sludge", "Filth fuzz into a saggy Sludge channel, 1x15 Tar Pit, a little reverb"],
    ["Slam Pit", "Slam, brutal and tech death", "Very tight lows, hard fast gate, Death channel, 4x12 Bog"],
    ["D-Beat Plague", "Crust punk, d-beat", "Filth into Crust, 4x12 Cesspool, small room"],
    ["Funeral Bell", "Funeral doom", "Sub octave, heavy sag, long dark echoes and a huge reverb"],
    ["Cavern Doom", "Death-doom", "Sludge channel, sub octave, wet room"],
    ["Rotting Crunch", "Lower-gain rhythm", "Crust channel with no pedal, for chords and crunch"],
    ["Mass Grave", "Modern death metal", "Tight boost into Death, a heavy low end, 4x12 Bog"],
    ["Frostbitten", "Second-wave black metal", "Thin, cold and saturated for tremolo picking, 4x12 Cesspool, "
     "a wide reverb"],
    ["Necro Hiss", "Raw black metal", "Filth fuzz into a cranked Crust channel, 2x12 Gutter, buzzing and lo-fi"],
], [1.25 * inch, 1.6 * inch, W - 2.85 * inch]))

story.append(CondPageBreak(3.0 * inch))
story.append(P("Recipes", "h2"))
story.append(P("Start from the preset named, then adjust as described."))
recipes = [
    ("Tighter, faster palm mutes (drop A to drop F).", "Start from <b>Slam Pit</b>. Raise <b>Tight</b> to 130–160 Hz, "
     "lower <b>Depth</b> to 3–4, and pull <b>Thump</b> down 2 dB. If the gate cuts off quiet notes, lower its "
     "Threshold."),
    ("A bigger, wider death metal wall.", "<b>Morbid Dirge</b>, Gain 6–7, Mid 6, and a little <b>Sewer</b> "
     "(Size 40%, Mix 8–10%). Record two separate takes and pan them hard left and right; that does more than any knob."),
    ("The Swedish chainsaw.", "<b>Stockholm Sewer</b>. Keep amp Gain low (3–5): the pedal does the work. Push "
     "<b>Gut</b> up 2 dB if it disappears behind drums."),
    ("Sludge that's thick but not mush.", "<b>Swamp Crawl</b>. If chords smear, lower <b>Sag</b> and raise "
     "<b>Tight</b> to 50–60 Hz. For more fuzz, raise the pedal's <b>Drive</b>."),
    ("Funeral doom with no bass player.", "<b>Funeral Bell</b>, <b>Sub</b> at 30–50%. Play slow single notes "
     "and power chords; the sub follows the lowest note."),
    ("Cold, buzzing black metal.", "<b>Frostbitten</b> for tremolo riffs, <b>Necro Hiss</b> for a rawer, "
     "rehearsal-tape sound. Keep <b>Bass</b> and <b>Depth</b> low; the thinness is the point. Raise the "
     "<b>Sewer</b> mix for more atmosphere."),
    ("A cutting crust tone.", "<b>D-Beat Plague</b>. Mid 7, Gutter cab, Gain 7–8. Leave the low end leaner than you "
     "think, since bass and drums fill it."),
]
for title, text in recipes:
    story.append(KeepTogether([Callout(title, text, BILE), Spacer(1, 6)]))
story.append(Spacer(1, 6))
story.append(Callout("Low tunings in one sentence:", "cut lows <i>before</i> the distortion (Tight), not just after it "
                     "(EQ). Distortion turns low-end mud into more mud; it can't turn it back.", RUST))

# 3b. Captures and TONE3000.
story += [PageBreak()]
story += section("Section 3, continued", "Captures and TONE3000",
                 "Besides its own channels, Septic Rig plays Neural Amp Modeler (NAM) captures: models of real amps "
                 "and pedals made by players who own them. Thousands are free on TONE3000, and you can search and load "
                 "them without leaving the plugin.")
cap_markers = {1: (384, 46), 2: (352, 222), 3: (850, 222), 4: (162, 520)}
story.append(Annotated(f"{IMAGES}/septic-rig-captures.png", (1180, 720), cap_markers))
story.append(P("A captured HM-2 in the Rot slot and a captured 5150 in the amp.", "caption"))
story.append(table([
    ["#", "What", "What it does"],
    ["1", "Find tones on TONE3000", "Opens the TONE3000 browser. Always there."],
    ["2", "Rot pedal card", "Shows in <b>CAPTURE</b> mode: the pedal capture that's loaded, who made it, and buttons to change it."],
    ["3", "Amp card", "Shows on the <b>CAPTURE</b> channel. Same idea, for an amp or a full rig (amp and cab)."],
    ["4", "Cab card", "The impulse response used by the User IR cabinet."],
], [0.35 * inch, 1.6 * inch, W - 1.95 * inch], first_bold=False))
story.append(Spacer(1, 4))
story.append(KeepTogether([P("The first time: sign in", "h2"), Steps([
    "Click <b>FIND TONES ON TONE3000</b> at the top of Septic Rig, then <b>CONTINUE</b>.",
    "Your web browser opens TONE3000. Sign in, or make a free account.",
    "TONE3000 shows its catalog. Either pick a tone right there (it loads into Septic Rig by itself), or just "
    "close the tab and go back to the plugin: you're signed in, and it stays signed in.",
]), Spacer(1, 4), Callout("Browser didn't come back?", "In the plugin click <b>Cancel</b>, then <b>CONTINUE</b> and "
                     "<b>Use a code instead</b>. Type the code it shows on the TONE3000 page that opens.", RUST)]))

story.append(Spacer(1, 10))
story.append(P("Finding a tone", "h2"))
story.append(Annotated(f"{IMAGES}/tone3000-search.png", (1180, 720),
                       {1: (400, 94), 2: (100, 160), 3: (210, 216), 4: (870, 216), 5: (200, 300), 6: (1054, 94)}))
story.append(P("The TONE3000 browser inside Septic Rig.", "caption"))
story.append(table([
    ["#", "What", "How to use it"],
    ["1", "Search", "Type an amp, a pedal, a band or a sound and press Return."],
    ["2", "Style shortcuts", "One click searches for a style, most downloaded first: Death Metal, HM-2 / Swedish, "
     "Sludge, Doom &amp; Stoner, Hardcore &amp; Crust, Black Metal, Fuzz, 5150 / 6505, Rectifier, Orange, Marshall, "
     "Metal Bass."],
    ["3", "Gear", "All, Amps &amp; Rigs, Pedals or Cab IRs. Opening the browser from a card picks the right one."],
    ["4", "Lists", "Your Favorites, Downloaded and Created tones, plus what's Trending and the Latest uploads."],
    ["5", "A tone", "Click it to see its details, its models and who made it."],
    ["6", "Browse TONE3000", "Opens the full site in your browser, with audio previews. Pick a tone there and it loads "
     "into Septic Rig by itself."],
], [0.35 * inch, 1.3 * inch, W - 1.65 * inch], first_bold=False))
story.append(Spacer(1, 6))
story.append(P("Loading it", "h2"))
story.append(Steps([
    "On a tone's page, pick a <b>MODEL</b> if there's more than one (creators often capture several gain settings).",
    "Click <b>LOAD INTO AMP</b> (or PEDAL, or CAB). It downloads and switches that part of the Rig to it. "
    "A full-rig capture turns the Rig's own cab off, since it already includes one.",
    "Click <b>CLOSE</b> and play. The card on the faceplate shows what's loaded and who made it.",
]))

story.append(CondPageBreak(2.5 * inch))
story.append(P("Playing a capture", "h2"))
story.append(table([
    ["Knob (amp on Capture)", "What it does now"],
    ["Drive", "Pushes the capture harder or softer (±15 dB in front of it). 5 is as it was captured."],
    ["Bass, Mid, Treble, Presence", "Shape the tone after the capture."],
    ["Level", "The capture's volume. Captures are matched in loudness on load, so switching doesn't jump."],
], [1.9 * inch, W - 1.9 * inch]))
story.append(Spacer(1, 6))
story.append(Callout("Your own files:", "<b>FILE...</b> on any card loads a .nam capture or a WAV/AIFF IR from your "
                     "Mac. Captures bought or downloaded elsewhere work the same way.", BILE))
story.append(Spacer(1, 6))
story.append(Callout("Moving a project to another Mac:", "the card says the file is missing. Click the card and "
                     "<b>LOAD</b> to download it again.", BILE))
story.append(Spacer(1, 6))
story.append(Callout("Credit where it's due:", "every tone on TONE3000 is made and shared by a player, under the "
                     "licence shown on its page. Powered by TONE3000: www.tone3000.com.", RUST))

# 4. Throat.
story += [PageBreak()]
story += section("Section 4", "Septic Throat", "Your voice runs through the panels top-left to bottom-right: clean-up, "
                 "gate, compression, extra voices, distortion, doubling, echo and reverb.")
throat_markers = {1: (604, 46), 2: (12, 104), 3: (252, 104), 4: (492, 104), 5: (732, 104), 6: (12, 376),
                  7: (352, 376), 8: (612, 376), 9: (872, 376)}
story.append(Annotated(f"{IMAGES}/septic-throat.png", (1060, 646), throat_markers))
story.append(P("Septic Throat with the Gutter Growl preset loaded.", "caption"))
story.append(table([
    ["#", "Panel", "Controls", "What they do"],
    ["1", "Header", "Presets, meters", "Same as Septic Rig."],
    ["2", "Throat", "Low Cut, High Cut", "Cut rumble and pops (Low Cut, 90 Hz) and hiss (High Cut, 16 kHz). Squeeze "
     "both together (300 Hz and 6 kHz) for a megaphone or telephone sound."],
    ["3", "Gate", "ON, Threshold, Release", "Silences breaths and room noise between phrases. Start at −50 dB and 120 ms."],
    ["4", "Crush", "Squash, De-ess", "<b>Squash</b> is a one-knob compressor that evens out loud and quiet. "
     "<b>De-ess</b> tames harsh S and T sounds."],
    ["5", "Voices", "Gut −12, Demon −7, Wraith +12", "Extra copies of your voice, pitched and blended underneath. "
     "<b>Gut</b> is an octave down, for cavernous gutturals. <b>Demon</b> is a fifth down, for evil harmony. "
     "<b>Wraith</b> is an octave up, for squeals and shrieks. All start at 0%."],
    ["6", "Filth", "Fry, Crust, Double", "<b>Fry</b> adds throat distortion and rasp. <b>Crust</b> crushes the sound "
     "lo-fi, like a blown PA. <b>Double</b> spreads a double-tracked copy wide left and right."],
    ["7", "Echo", "ON, Time, Repeats, Mix", "Dark echo. Short times (90–140 ms) give a punk slapback; long ones "
     "(400–700 ms) suit doom."],
    ["8", "Crypt", "ON, Size, Pre-delay, Mix", "Dark reverb. On by default, at 12% mix."],
    ["9", "Levels", "Input, Output", "Level in and out. Aim for the IN meter in its top half when you're loudest."],
], [0.3 * inch, 0.7 * inch, 1.35 * inch, W - 2.35 * inch], first_bold=False))

story.append(CondPageBreak(2.6 * inch))
story.append(P("Factory presets", "h2"))
story.append(table([
    ["Preset", "Sound"],
    ["Gutter Growl", "Death metal low growl: an octave-down shadow and grit under your voice."],
    ["Cavern Possession", "Two sub voices in a huge wet cave. Something crawled out of the pit."],
    ["Pig Squeal", "Slam squeals: pitched up, shredded and gurgling."],
    ["Crust Shout", "D-beat vocals through a blown PA horn, with slapback echo."],
    ["Sermon of Rot", "Doom chant: doubled wide, a fifth below, a long dark hall."],
    ["Dry Scream", "Black and death metal highs: compressed, raspy, de-essed hard."],
], [1.5 * inch, W - 1.5 * inch]))
story.append(P("Recipes", "h2"))
for title, text in [
    ("Deeper gutturals without wrecking your voice.", "<b>Gutter Growl</b>, then raise <b>Gut</b> to 60–75%. The "
     "plugin supplies the depth, so you can growl at a comfortable pitch. Add a touch of <b>Demon</b> for a "
     "nastier edge."),
    ("Squeals.", "<b>Pig Squeal</b>. More <b>Wraith</b> for higher, more <b>Fry</b> for wetter gurgle. The Low Cut "
     "at 200 Hz keeps it thin and piercing."),
    ("Crust and d-beat shouting.", "<b>Crust Shout</b>. For even more lo-fi, push <b>Crust</b> to 60%; for more "
     "intelligible words, lower <b>Fry</b>."),
    ("Doom choir.", "<b>Sermon of Rot</b> with <b>Double</b> at 70–80% and Crypt <b>Size</b> near the top. Sing long "
     "notes and let the reverb carry them."),
]:
    story.append(KeepTogether([Callout(title, text, BILE), Spacer(1, 6)]))
story.append(Callout("Microphone tips.", "Use headphones, not speakers, while monitoring, or the mic hears the reverb "
                     "and feeds back. Stay a hand's width from a dynamic mic (an SM58 is ideal for screaming). If "
                     "the IN meter turns red on your loudest screams, turn the interface down, not the plugin.", RUST))

# 5. Troubleshooting.
story += [PageBreak()]
story += section("Section 5", "Troubleshooting")
faq = [
    ("The plugins don't appear in Logic.",
     "Quit Logic and reopen it. If they still aren't there, open " + menu("Logic Pro", "Settings", "Plug-in Manager") +
     ", find <b>Septic Audio</b> in the list, select both plugins and click <b>Reset &amp; Rescan Selection</b>. "
     "Make sure <b>Audio Units</b> was ticked when you installed (run the installer again to check)."),
    ("Logic says the plugin failed validation.",
     "In the Plug-in Manager, select the plugin and click <b>Reset &amp; Rescan Selection</b>. If it still fails, "
     "tick <b>Use</b> next to it to load it anyway, and tell whoever gave you the installer."),
    ("I hear nothing.",
     "Check the track's <b>Input Monitoring</b> is on, the track's input is the one you're plugged into, and the "
     "plugin's IN meter moves when you play. If IN moves but OUT doesn't, the gate may be shut: lower its "
     "<b>Threshold</b>, or switch the gate off to test."),
    ("There's a delay between playing and hearing.",
     "Lower " + menu("Logic Pro", "Settings", "Audio") + " › <b>I/O Buffer Size</b> to 64 or 128. The plugins "
     "themselves add only a fraction of a millisecond."),
    ("It crackles or drops out.",
     "Raise the I/O Buffer Size a step (to 256), close other apps, or freeze tracks you're not working on. Each "
     "copy of Septic Rig uses noticeably more processing than Septic Throat, because of how much it oversamples."),
    ("It sounds thin, fizzy or like a broken speaker.",
     "Check the Cab is <b>ON</b> (lit). Without the cabinet you hear the raw amp, which is meant for a real speaker. "
     "Also check the IN meter isn't turning red, and that your interface's input isn't clipping."),
    ("Notes get chopped off.",
     "The gate is shutting too early: lower its <b>Threshold</b> (toward −70 dB) or lengthen its <b>Release</b>."),
    ("Noise or hum between riffs.",
     "Raise the gate's <b>Threshold</b> (toward −45 dB). Single-coil pickups and nearby screens and lights hum more; "
     "humbuckers and distance help."),
    ("TONE3000 says it's busy, or search stops working.",
     "TONE3000 limits how often one account can search. Wait a minute, or click <b>BROWSE TONE3000</b> to search "
     "on the website instead: picking a tone there still loads it straight into the plugin."),
    ("A tone has no picture.",
     "Some pictures are in a format the plugin can't show. The tone still loads and plays normally."),
    ("A capture sounds much too quiet, loud or fizzy.",
     "Check the Cab: a <b>full rig</b> (Amp + Cab) capture wants the Rig's Cab <b>off</b>; an <b>amp</b> capture "
     "wants it <b>on</b>. Loading from the browser sets this for you, loading from a file doesn't."),
    ("My saved preset is gone.",
     "Presets are saved per Mac user, in ~/Library/Application Support/Septic Suite. They don't sync between Macs; "
     "copy that folder across to share them."),
]
for q, a in faq:
    story.append(KeepTogether([P(q, "h3"), P(a)]))

# 6. Quick reference.
story += [PageBreak()]
story += section("Section 6", "Quick reference: Septic Rig")
story.append(table([
    ["Panel", "Control", "Range", "Default"],
    ["Gate", "Threshold / Release", "−96 to −20 dB / 5–500 ms", "−58 dB / 45 ms"],
    ["Rot", "Mode", "Off, Tight, Chainsaw, Filth, Capture", "Tight"],
    ["", "Drive / Tone / Level", "0–10 / 0–10 / ±12 dB", "1.5 / 5 / +6 dB"],
    ["", "Tight / Sub", "20–400 Hz / 0–100%", "90 Hz / 0%"],
    ["Amp", "Channel", "Sludge, Death, Crust, Capture", "Death"],
    ["", "Gain, Bass, Mid, Treble", "0–10", "7, 5.5, 5, 6"],
    ["", "Presence, Depth, Master, Sag", "0–10", "5.5, 5, 5, 4"],
    ["Cab", "Cabinet", "Cesspool 4x12, Bog 4x12, Gutter 2x12, Tar Pit 1x15, User IR", "Cesspool"],
    ["", "Mic / Low Cut / High Cut", "−1 to +1 / 20–200 Hz / 3–20 kHz", "0 / 45 Hz / 11 kHz"],
    ["EQ", "Thump, Mud, Gut, Bite, Fizz", "±12 dB at 85, 260, 750, 2.6k, 6k Hz", "0 dB"],
    ["Drip", "Time / Repeats / Mix", "40–1500 ms / 0–100% / 0–100%", "Off: 420 ms / 30% / 20%"],
    ["Sewer", "Size / Pre-delay / Mix", "0–100% / 0–200 ms / 0–100%", "Off: 60% / 25 ms / 15%"],
    ["Levels", "Input / Output", "±24 dB / −36 to +12 dB", "0 dB / −6 dB"],
], [0.75 * inch, 1.85 * inch, W - 4.1 * inch, 1.5 * inch]))
story.append(Spacer(1, 18))
story.append(P("Quick reference: Septic Throat", "h1"))
story.append(Spacer(1, 4))
story.append(table([
    ["Panel", "Control", "Range", "Default"],
    ["Throat", "Low Cut / High Cut", "20–1000 Hz / 1–20 kHz", "90 Hz / 16 kHz"],
    ["Gate", "Threshold / Release", "−90 to −20 dB / 10–600 ms", "On: −50 dB / 120 ms"],
    ["Crush", "Squash / De-ess", "0–100%", "45% / 30%"],
    ["Voices", "Gut −12 / Demon −7 / Wraith +12", "0–100%", "0%"],
    ["Filth", "Fry / Crust / Double", "0–100%", "25% / 0% / 15%"],
    ["Echo", "Time / Repeats / Mix", "40–1500 ms / 0–100% / 0–100%", "Off: 360 ms / 30% / 20%"],
    ["Crypt", "Size / Pre-delay / Mix", "0–100% / 0–200 ms / 0–100%", "On: 55% / 40 ms / 12%"],
    ["Levels", "Input / Output", "±24 dB / −36 to +12 dB", "0 dB / 0 dB"],
], [0.75 * inch, 1.85 * inch, W - 4.1 * inch, 1.5 * inch]))

# Appendix.
story += [PageBreak()]
story += section("Appendix", "For whoever builds the installer", "Everyone else can skip this page.")
story.append(P(
    "The installer is built on a Mac from the project's source code with two scripts. You need Xcode (or its Command "
    "Line Tools) and CMake (<font face='Courier'>brew install cmake</font>)."))
story.append(table([
    ["Command (run in the project folder)", "What it does"],
    ["<font face='Courier'>./scripts/build-macos.sh</font>", "Builds both plugins for Apple silicon and Intel, runs the "
     "test suite, and copies the plugins into ~/Library/Audio/Plug-Ins on this Mac only."],
    ["<font face='Courier'>./scripts/make-installer.sh</font>", "Builds everything and produces "
     f"<b>dist/{DMG}</b>: the file to hand out. This guide goes inside it and into Applications › Septic Suite."],
], [2.5 * inch, W - 2.5 * inch]))
story.append(P("Signing, so nobody sees a warning", "h2"))
story.append(P(
    "With an Apple Developer account, the installer script signs and notarizes the disk image automatically, so it "
    "opens on any Mac without the security steps in Section 1. Set it up once:"))
story.append(Steps([
    "In Xcode, open " + menu("Settings", "Accounts") + ", select your team, click <b>Manage Certificates…</b>, and "
    "add a <b>Developer ID Application</b> and a <b>Developer ID Installer</b> certificate.",
    "At account.apple.com, under " + menu("Sign-In and Security", "App-Specific Passwords") + ", create a password. "
    "Then in Terminal run:<br/><font face='Courier' size='9'>xcrun notarytool store-credentials septic-notary "
    "--apple-id YOUR-APPLE-ID --team-id YOUR-TEAM-ID --password THE-APP-SPECIFIC-PASSWORD</font>",
    "Run <font face='Courier'>./scripts/make-installer.sh</font>. Its first lines say whether it found the "
    "certificates and the notary profile. Notarizing adds a few minutes.",
]))
story.append(Spacer(1, 8))
story.append(Callout("Updating.", "Build a new disk image, then give it out the same way. Running the new installer "
                     "replaces the old plugins; saved presets are kept. Logic may need restarting to load the new version."))


# ------------------------------------------------------------------ build

doc = BaseDocTemplate(OUT, pagesize=letter, leftMargin=MARGIN, rightMargin=MARGIN, topMargin=0.85 * inch,
                      bottomMargin=0.8 * inch, title="Septic Suite: Walkthrough and User Guide",
                      author="Septic Audio", subject="Septic Rig and Septic Throat for Logic Pro")
frame = Frame(MARGIN, 0.8 * inch, PAGE_W - 2 * MARGIN, PAGE_H - 1.65 * inch, id="body", leftPadding=0,
              rightPadding=0, topPadding=0, bottomPadding=0)
doc.addPageTemplates([
    PageTemplate(id="cover", frames=[frame], onPage=cover),
    PageTemplate(id="body", frames=[frame], onPage=page),
])
doc.build(story)
print("wrote", OUT)
