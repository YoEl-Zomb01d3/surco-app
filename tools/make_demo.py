#!/usr/bin/env python3
"""Builds demo MP3s (synth music, generated covers, original lyrics with
translations) to try Surco without real music. Needs ffmpeg with libmp3lame.

    python3 tools/make_demo.py OUT_DIR            # 6 songs
    python3 tools/make_demo.py OUT_DIR --many     # + ~40 more: albums, artists, singles
"""
import os
import struct
import subprocess
import sys
import tempfile

# Lyrics are original (written for this demo); times in seconds.
SONGS = [
    dict(title="Neon Rivers", artist="Luma Vale", album="Midnight Atlas", genre="Synthpop", year=2025, track=1,
         base=220, tempo=2.0, scale=[0, 3, 7, 10, 12, 10, 7, 3], seconds=75,
         cover="gradients=s=900x900:c0=0xff5a3c:c1=0x3a4ce0:c2=0xf6e648:n=3:type=spiral:seed=7:speed=0",
         lang="eng",
         lyrics=[(6.0, "City lights are bleeding blue"), (10.0, "Every street a river through"),
                 (14.0, "I keep drifting back to you"), (18.0, "Neon rivers, carry me home"),
                 (22.0, ""), (24.0, "Paper boats on silver streams"), (28.0, "Folded wishes, folded dreams"),
                 (32.0, "Nothing's ever what it seems"), (36.0, "Neon rivers, carry me home")],
         translations={
             "spa": ["Las luces de la ciudad se tiñen de azul", "Cada calle es un río que pasa",
                     "Sigo volviendo hacia ti", "Ríos de neón, llévenme a casa", "",
                     "Barcos de papel en arroyos de plata", "Deseos doblados, sueños doblados",
                     "Nada es lo que parece", "Ríos de neón, llévenme a casa"],
             "rus": ["Огни города истекают синевой", "Каждая улица — река",
                     "Я всё возвращаюсь к тебе", "Неоновые реки, унесите меня домой", "",
                     "Бумажные лодки в серебряных ручьях", "Сложенные желания, сложенные мечты",
                     "Ничто не то, чем кажется", "Неоновые реки, унесите меня домой"],
             "zho": ["城市的灯光渗出蓝色", "每条街道都是一条河", "我一次次漂回你身边", "霓虹之河，带我回家", "",
                     "银色溪流上的纸船", "折起的愿望，折起的梦", "一切都不是看上去那样", "霓虹之河，带我回家"],
         }),
    dict(title="Orbit", artist="Luma Vale", album="Midnight Atlas", genre="Synthpop", year=2025, track=2,
         base=196, tempo=2.5, scale=[0, 5, 7, 12, 7, 5, 3, 0], seconds=60,
         cover="gradients=s=900x900:c0=0x14141a:c1=0xc4b2ff:c2=0x94e2c8:n=3:type=radial:seed=3:speed=0",
         lang="eng",
         lyrics=[(4.0, "Round and round the quiet moon"), (8.0, "Gravity hums a lonely tune"),
                 (12.0, "Hold me close, we'll fall in soon"), (16.0, "We're in orbit, we're in orbit")],
         translations={"spa": ["Vueltas y vueltas a la luna callada", "La gravedad tararea una canción solitaria",
                               "Abrázame, pronto vamos a caer", "Estamos en órbita, estamos en órbita"]}),
    dict(title="Sol de Invierno", artist="Ana Brisa", album="Estaciones", genre="Latin", year=2024, track=1,
         base=247, tempo=3.0, scale=[0, 4, 7, 11, 12, 11, 7, 4], seconds=70,
         cover="gradients=s=900x900:c0=0xffd23c:c1=0xff6a4a:n=2:type=linear:seed=11:speed=0",
         lang="spa",
         lyrics=[(5.0, "Un sol de invierno en la ventana"), (9.0, "Me dice que no todo acaba"),
                 (13.0, "Que el frío también es mañana"), (17.0, "Y que la luz siempre regresa")],
         translations={"eng": ["A winter sun on the window", "Tells me not everything ends",
                               "That the cold is also tomorrow", "And the light always comes back"],
                       "por": ["Um sol de inverno na janela", "Me diz que nem tudo acaba",
                               "Que o frio também é amanhã", "E que a luz sempre volta"]}),
    dict(title="Concrete Bloom", artist="The Paper Tigers", album="Bloom", genre="Rock", year=2023, track=1,
         base=165, tempo=4.0, scale=[0, 0, 7, 5, 3, 3, 5, 7], seconds=65,
         cover="gradients=s=900x900:c0=0xe8e3d8:c1=0x0e0e10:c2=0xff6a4a:n=3:type=circular:seed=21:speed=0",
         lang="eng", lyrics=[], translations={}),
    dict(title="Static Hearts", artist="The Paper Tigers", album="Bloom", genre="Rock", year=2023, track=2,
         base=147, tempo=4.0, scale=[0, 3, 5, 7, 5, 3, 0, -2], seconds=55,
         cover="gradients=s=900x900:c0=0xff8cb0:c1=0x3a4ce0:n=2:type=radial:seed=5:speed=0",
         lang="eng", lyrics=[], translations={}),
    dict(title="Kite Season", artist="Mori & Ko", album="", genre="Lo-Fi", year=2026, track=0,
         base=262, tempo=1.5, scale=[0, 2, 4, 7, 9, 7, 4, 2], seconds=50,
         cover=None, lang="eng", lyrics=[], translations={}),
]


# A bigger made-up library: (artist, album, year, genre, [titles]); album "" = singles.
MANY = [
    ("Luma Vale", "Glass Weather", 2024, "Synthpop", ["Glass Weather", "Satellite Hearts", "Low Tide", "Polaroid Summer", "Afterglow"]),
    ("Ana Brisa", "Mareas", 2025, "Latin", ["Mareas", "Cielo de Abril", "Volver a Empezar", "Arena y Sal"]),
    ("The Paper Tigers", "Fault Lines", 2025, "Rock", ["Fault Lines", "Red Static", "Highway Ghosts", "Burnt Postcards", "Undertow", "Last Exit"]),
    ("Kaito Mori", "夜の街", 2024, "City Pop", ["夜の街", "Blue Tokyo", "Sakura Drive"]),
    ("Noa Klein", "Velvet Rooms", 2023, "Jazz", ["Velvet Rooms", "Smoke & Mirrors", "Late Bloomer", "Quiet Hours"]),
    ("Solenne", "Lumière", 2026, "Chanson", ["Lumière", "Rue des Lilas", "Minuit"]),
    ("Dario Fuentes", "Norte", 2022, "Indie", ["Norte", "Ciudad Dormida", "Faros", "Kilómetro Cero", "Ultramar"]),
    ("Mori & Ko", "", 2026, "Lo-Fi", ["Rainy Window", "Paper Planes"]),
    ("Iris Moon", "", 2025, "Pop", ["Gold Rush", "Neon Prayer"]),
    ("Volkov", "", 2024, "Electronic", ["Северный свет"]),
    ("Ana Brisa", "", 2026, "Latin", ["Lluvia de Verano"]),
    ("Hana Seo", "", 2025, "K-Pop", ["별빛 (Starlight)"]),
]
PALETTE = [0xff5a3c, 0x3a4ce0, 0xf6e648, 0x94e2c8, 0xc4b2ff, 0xff8cb0, 0x14141a, 0xe8e3d8, 0x2f7d5b, 0xd4a017, 0x7a1f2b, 0x1d2b5c]
TYPES = ["linear", "radial", "circular", "spiral"]


def many_songs():
    out, k = [], 0
    for ai, (artist, album, year, genre, titles) in enumerate(MANY):
        for ti, title in enumerate(titles):
            k += 1
            # every album shares one look; singles each get their own; a few have no cover
            seed = ai * 7 + (0 if album else ti * 3)
            c = [PALETTE[(seed + j * 5) % len(PALETTE)] for j in range(3)]
            cover = None if (not album and k % 3 == 0) else (
                "gradients=s=900x900:c0=0x%06x:c1=0x%06x:c2=0x%06x:n=3:type=%s:seed=%d:speed=0"
                % (c[0], c[1], c[2], TYPES[seed % 4], seed + 1))
            base = [147, 165, 196, 220, 247, 262][k % 6]
            scales = [[0, 3, 7, 10, 12, 10, 7, 3], [0, 4, 7, 11, 12, 11, 7, 4], [0, 2, 4, 7, 9, 7, 4, 2], [0, 5, 7, 12, 7, 5, 3, 0]]
            lyr = []
            if k % 4 == 1:  # some songs carry lyrics
                lyr = [(4.0 + 4 * i, line) for i, line in enumerate(
                    [title, "Somewhere the night is still awake", "We sing it slow, we sing it loud", title])]
            out.append(dict(title=title, artist=artist, album=album, genre=genre, year=year,
                            track=ti + 1 if album else 0, base=base, tempo=1.5 + (k % 4) * 0.75,
                            scale=scales[k % 4], seconds=30 + (k * 7) % 40, cover=cover, lang="eng",
                            lyrics=lyr, translations={}))
    return out


def frame(fid, payload):
    return fid.encode() + struct.pack(">I", len(payload)) + b"\0\0" + payload


def utf16(s, term=False):
    return b"\xff\xfe" + s.encode("utf-16-le") + (b"\0\0" if term else b"")


def text_frame(fid, s):
    return frame(fid, b"\x01" + utf16(s)) if s else b""


def build_tag(song, cover_jpg):
    body = b""
    body += text_frame("TIT2", song["title"])
    body += text_frame("TPE1", song["artist"])
    body += text_frame("TALB", song["album"])
    body += text_frame("TCON", song["genre"])
    body += text_frame("TYER", str(song["year"]))
    if song["track"]:
        body += text_frame("TRCK", str(song["track"]))
    if song["lyrics"]:
        plain = "\n".join(t for _, t in song["lyrics"])
        body += frame("USLT", b"\x01" + song["lang"].encode() + utf16("", True) + utf16(plain))
        times = ",".join("%.2f" % t for t, _ in song["lyrics"])
        body += frame("TXXX", b"\x01" + utf16("SURCO_TIMES", True) + utf16(times))
        for lang, lines in song["translations"].items():
            body += frame("USLT", b"\x01" + lang.encode() + utf16("", True) + utf16("\n".join(lines)))
    if cover_jpg:
        body += frame("APIC", b"\x00image/jpeg\x00\x03\x00" + cover_jpg)
    size = len(body)
    ss = bytes([(size >> 21) & 0x7F, (size >> 14) & 0x7F, (size >> 7) & 0x7F, size & 0x7F])
    return b"ID3\x03\x00\x00" + ss + body


def synth_expr(song):
    n = "mod(floor(t*%g),8)" % song["tempo"]
    semis = "+".join("eq(%s,%d)*%d" % (n, i, s) for i, s in enumerate(song["scale"]))
    f = "%g*pow(2,(%s)/12)" % (song["base"], semis)
    beat = 1.0 / song["tempo"]
    lead = "0.22*sin(2*PI*%s*t)*exp(-4*mod(t,%g))" % (f, beat)
    pad = "0.08*sin(2*PI*%g*t)+0.06*sin(2*PI*%g*t)" % (song["base"] / 2, song["base"] * 0.75)
    kick = "0.35*sin(2*PI*52*t)*exp(-18*mod(t,%g))" % (beat * 2)
    hat = "0.03*(random(0)-0.5)*exp(-40*mod(t+%g,%g))" % (beat / 2, beat)
    return "%s+%s+%s+%s" % (lead, pad, kick, hat)


def render_cover(spec, path):
    """Renders a lavfi source to a JPEG. Older or newer ffmpeg builds reject some
    `gradients` options (type, speed): drop them one by one, then fall back to a
    plain color taken from the spec."""
    import re
    attempts = [spec]
    for opt in ("speed", "type"):
        attempts.append(re.sub(r":%s=[^:]*" % opt, "", attempts[-1]))
    m = re.search(r"c0=0x([0-9a-fA-F]{6})", spec)
    attempts.append("color=c=0x%s:s=900x900" % (m.group(1) if m else "808080"))
    for src in attempts:
        r = subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", src,
                            "-frames:v", "1", "-q:v", "3", path], capture_output=True)
        if r.returncode == 0:
            return
    raise RuntimeError("ffmpeg could not render a cover: " + spec)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else "demo"
    songs = SONGS + (many_songs() if "--many" in sys.argv else [])
    os.makedirs(out, exist_ok=True)
    tmp = tempfile.mkdtemp()
    for song in songs:
        raw = os.path.join(tmp, "raw.mp3")
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i",
                        "aevalsrc=exprs='%s':s=44100:d=%d" % (synth_expr(song), song["seconds"]),
                        "-ac", "2", "-c:a", "libmp3lame", "-b:a", "160k", "-write_xing", "1",
                        "-id3v2_version", "0", "-write_id3v1", "0", raw], check=True)
        cover = None
        if song["cover"]:
            cj = os.path.join(tmp, "cover.jpg")
            render_cover(song["cover"], cj)
            cover = open(cj, "rb").read()
        data = build_tag(song, cover) + open(raw, "rb").read()
        name = "%s - %s.mp3" % (song["artist"], song["title"].replace("/", "-"))
        with open(os.path.join(out, name), "wb") as fh:
            fh.write(data)
        print(name)


if __name__ == "__main__":
    main()
