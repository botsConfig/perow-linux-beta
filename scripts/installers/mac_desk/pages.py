"""The small test pages of the desk test (mac_desk.sh), written into the folder that is then served on 127.0.0.1.

Usage: python3 pages.py <folder>
The places of links and fields are fixed in CSS pixels, because the scenarios click at them.
"""
import math
import os
import struct
import sys
import wave
import zlib


def write(folder, name, data):
    mode = "wb" if isinstance(data, bytes) else "w"
    with open(os.path.join(folder, name), mode, **({} if mode == "wb" else {"encoding": "utf-8"})) as out:
        out.write(data)


def page(title, body, style=""):
    return (
        '<!doctype html><html lang="en"><head><meta charset="utf-8"><title>' + title + "</title><style>"
        "body{margin:0;font:18px -apple-system,sans-serif;background:#fff;color:#111;height:1600px}"
        ".at{position:absolute;left:20px;width:400px;height:60px;line-height:60px;box-sizing:border-box}"
        + style + "</style></head><body>" + body + "</body></html>"
    )


def block(top, tag, inner, extra=""):
    return "<%s class=at style='top:%dpx' %s>%s</%s>" % (tag, top, extra, inner, tag)


def png(width, height, colour):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    rows = b"".join(b"\x00" + bytes(colour) * width for _ in range(height))
    return (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(rows))
        + chunk(b"IEND", b"")
    )


def main(folder):
    link = "style='background:#dde'"
    write(folder, "index.html", page("Desk start", "".join([
        block(20, "a", "Open the second page", "href='two.html' style='top:20px;background:#dde'"),
        block(100, "a", "Download a file", "href='file.bin' download style='top:100px;background:#ded'"),
        block(180, "button", "Change the address without loading", "style='top:180px' onclick=\"history.pushState({},'','/pushed-address')\""),
        block(260, "a", "Open the video page", "href='video.html' style='top:260px;background:#edd'"),
        block(340, "p", "Highlightable words stand in this sentence", "style='top:340px;margin:0'"),
        "<div style='position:absolute;top:430px;left:20px'><img src='red.png' alt='red'> <img src='green.png' alt='green'>"
        " <img src='blue.png' alt='blue'></div>",
    ])))
    write(folder, "two.html", page("Desk second page", block(20, "a", "Back to the start", "href='index.html' " + link)))
    sentences = "".join(
        "<p>Paragraph %d of a long article. The quick brown fox jumps over the lazy dog, and then it does so once more, "
        "so that a reader view has enough words to work with and a search has more than one match.</p>" % n
        for n in range(1, 25)
    )
    write(folder, "article.html", page("Desk article", "<article><h1>A long article</h1>" + sentences + "</article>",
                                       "article{max-width:640px;margin:20px auto}body{height:auto}"))
    write(folder, "video.html", page("Desk video", (
        "<video id=v muted autoplay playsinline controls style='position:absolute;top:20px;left:20px;width:480px;height:270px'></video>"
        "<audio src='tone.wav' controls loop style='position:absolute;top:310px;left:20px;width:400px'></audio>"
        "<canvas id=c width=480 height=270 style='display:none'></canvas>"
        "<script>const c=document.getElementById('c'),g=c.getContext('2d');let n=0;"
        "setInterval(()=>{n++;g.fillStyle='#223';g.fillRect(0,0,480,270);g.fillStyle='#fd0';g.fillRect((n*7)%440,115,40,40);"
        "g.font='32px sans-serif';g.fillText('frame '+n,20,40)},40);"
        "const v=document.getElementById('v');v.srcObject=c.captureStream(25);v.play().catch(()=>{});</script>"
    )))
    write(folder, "login.html", page("Desk sign-in", (
        "<form action='welcome.html' method='get'>"
        "<input class=at style='top:20px' name='username' autocomplete='username' placeholder='User name'>"
        "<input class=at style='top:100px' name='password' type='password' autocomplete='current-password' placeholder='Password'>"
        "<button class=at style='top:180px' type='submit'>Sign in</button></form>"
    )))
    write(folder, "welcome.html", page("Desk signed in", block(20, "p", "You are signed in.", "style='top:20px;margin:0'")))
    for name, colour in (("red.png", (220, 60, 60)), ("green.png", (60, 170, 90)), ("blue.png", (60, 100, 220))):
        write(folder, name, png(220, 160, colour))
    write(folder, "file.bin", os.urandom(2 * 1024 * 1024))
    with wave.open(os.path.join(folder, "tone.wav"), "wb") as tone:
        tone.setnchannels(1)
        tone.setsampwidth(2)
        tone.setframerate(8000)
        tone.writeframes(b"".join(struct.pack("<h", int(3000 * math.sin(i * 2 * math.pi * 330 / 8000))) for i in range(8000 * 20)))


if __name__ == "__main__":
    main(sys.argv[1])
