"""Show builder/compat.json in a Discord forum: one post per game, with its results and tags. Only ever reads the file.

python forum.py           make and update the posts
python forum.py --test    print the cards, touch nothing

Needs COMPAT_BOT_TOKEN (a Discord bot's token) and COMPAT_FORUM_ID. Nothing is stored here: a post is found again by the 3DS title
IDs in its footer, so a game can be renamed in the list without getting a second post.
"""
import json, os, re, sys, time, unicodedata, urllib.error, urllib.parse, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
COMPAT = ROOT / "builder" / "compat.json"
REPO = "https://github.com/J-Glitch2502/3dii-u"
DISCORD = "https://discord.com/api/v10"
ART = "libretro-thumbnails/Nintendo_-_Nintendo_3DS"
# the second source, for games that are not in the first: covers by product code, and the list that gives the code for a title ID
COVERS = "https://art.gametdb.com/3ds/coverM"
TITLES = "https://raw.githubusercontent.com/hax0kartik/3dsdb/master/jsons/list_{}.json"
REGIONS = {"E": "US", "P": "EN", "J": "JA", "K": "KO", "W": "ZHTW"}  # a code's last letter -> the covers' folder
CODES = {"00040000000C6600": "JKZE"}  # Flipnote Studio 3D, not in the list
FILES = "https://raw.githubusercontent.com/J-Glitch2502/3dii-u/main/.github/compat-forum"
NO_ART = f"{FILES}/no-box-art.png"
OWN = {p.stem for p in (Path(__file__).parent / "covers").glob("*.jpg")}  # our own covers, <3DS title ID>.jpg: they go first
STATUSES = {"Complete": ("\U0001F3C6", 0xF1C40F), "Plays": ("\u2705", 0x2ECC71), "Limited": ("\u26A0\uFE0F", 0xE67E22), "Untested": ("\u2753", 0x95A5A6)}
BEST = list(STATUSES)  # best first
PLATFORMS = {"Wii U": "\U0001F3AE", "Cemu": "\U0001F5A5\uFE0F"}
# devkitPro's default title, so it says nothing about which program was tested
NOT_A_GAME = {"built with devkitarm & libctru"}
# the list's name -> the name in the box art collection, where they differ
ART_NAMES = {
    "Virtue's Last Reward": "Zero Escape - Virtue's Last Reward",
    "Devil Survivor 2 Record Breaker": "Shin Megami Tensei - Devil Survivor 2 - Record Breaker",
    "ACE COMBAT AH LEGACY +": "Ace Combat - Assault Horizon Legacy",
    "Fire Emblem Fates": "Fire Emblem Fates - Conquest",
    "Rhythm Heaven Megamix": "Rhythm Paradise Megamix",
    "Dragon Quest VIII": "Dragon Quest VIII - Journey of the Cursed King",
    "New Super Mario Bros. 2: Gold Edition": "New Super Mario Bros. 2",
    "METAL GEAR SOLID SNAKE EATER 3D": "Metal Gear Solid 3D - Snake Eater",
    "PES 2013 3D": "Pro Evolution Soccer 2013 3D",
}


def http(method, url, body=None, headers=None):
    data = None if body is None else json.dumps(body).encode()
    for attempt in range(8):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, data, {"Content-Type": "application/json", **(headers or {})}, method=method), timeout=60) as r:
                raw = r.read()
            return json.loads(raw) if raw else None
        except urllib.error.HTTPError as e:
            # a POST that failed inside Discord may still have made the post: the next run sees whether it did
            if attempt == 7 or not (e.code == 429 or e.code >= 500 and method != "POST"):
                print(f"{method} {urllib.parse.urlsplit(url).path}: {e.code} {e.read().decode('utf-8', 'replace')[:500]}")
                raise
            wait = e.headers.get("Retry-After") or ""
            time.sleep(float(wait) + 0.5 if re.fullmatch(r"[\d.]+", wait) else 2 ** attempt)


def discord(method, path, body=None):
    return http(method, DISCORD + path, body, {"Authorization": f"Bot {os.environ['COMPAT_BOT_TOKEN'].strip()}", "User-Agent": f"DiscordBot ({REPO}, 1.0)"})


def plain(name):
    """a name to compare by: no accents, signs, regions or 'the'"""
    name = unicodedata.normalize("NFKD", re.sub("[®™]", "", name))
    name = re.sub(r"\(.*?\)|\[.*?\]", "", "".join(c for c in name if not unicodedata.combining(c)).lower())
    return re.sub(r"\W", "", re.sub(r"\bthe\b", "", re.sub("[&_]", " and ", name)))


def box_art():
    token = os.environ.get("GITHUB_TOKEN", "").strip()
    tree = http("GET", f"https://api.github.com/repos/{ART}/git/trees/HEAD?recursive=1", headers={"User-Agent": "compat-forum", **({"Authorization": f"Bearer {token}"} if token else {})})
    art = {}
    for item in tree["tree"]:
        folder, _, file = item["path"].partition("/")
        if folder == "Named_Boxarts" and file.endswith(".png") and item["mode"] != "120000":  # links hold a name, not a picture
            art.setdefault(plain(file[:-4]), f"https://raw.githubusercontent.com/{ART}/HEAD/{urllib.parse.quote(item['path'])}")
    return art


def covers(wanted):
    """{title ID: cover} for these title IDs, from the second source; None if it can't be reached"""
    try:
        codes = {}
        for region in ("US", "GB", "JP", "KR", "TW"):
            for title in http("GET", TITLES.format(region), headers={"User-Agent": "compat-forum"}):
                codes.setdefault(title["TitleID"].upper(), (title.get("Product Code") or "").split("-")[-1])
        found = {}
        for program_id, code in {**codes, **CODES}.items():
            if program_id not in wanted or not re.fullmatch("[A-Z0-9]{4}", code):
                continue
            url = f"{COVERS}/{REGIONS.get(code[-1], 'EN')}/{code}.jpg"
            try:
                urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "compat-forum"}, method="HEAD"), timeout=30).close()
                found[program_id] = url
            except urllib.error.HTTPError as e:
                if e.code != 404:
                    raise
        return found
    except Exception as e:  # pictures are no reason to leave the results out of date
        print("The second source of covers failed, so posts keep the picture they have:", repr(e))
        return None


def first_source(game, art):
    own = next((i for i in game["ids"] if i in OWN), None)
    return f"{FILES}/covers/{own}.jpg" if own else art.get(plain(ART_NAMES.get(game["name"], game["name"])))


def games(compat):
    """[{name, ids, results: {platform: [(status, edition, note)]}}]: the Builder's list (gui.build_compat_list), one entry per name"""
    profiles = {k: g for k, g in compat.items() if not k.startswith("_")}
    wiiu, cemu = {**profiles, **compat.get("_wiiu", {})}, compat.get("_cemu", {})
    found = {}
    for program_id in sorted(wiiu.keys() | cemu.keys()):
        console, emulator = wiiu.get(program_id, {}), cemu.get(program_id)
        name = console.get("name") or (emulator or {}).get("name") or profiles.get(program_id, {}).get("name") or program_id
        if name.casefold() in NOT_A_GAME:
            continue
        game = found.setdefault(plain(name) or name, {"name": name, "ids": [], "results": {}})
        if game["name"].isupper() and not name.isupper():
            game["name"] = name
        game["ids"].append(program_id)
        for platform, entry, default in (("Wii U", console, "Untested"), ("Cemu", emulator, "Plays")):
            if entry:
                result = entry.get("status", default), entry.get("edition", ""), entry.get("note", "").strip()
                results = game["results"].setdefault(platform, [])
                if result not in results:
                    results.append(result)
    return sorted(found.values(), key=lambda g: g["name"].casefold())


def rank(result):
    return BEST.index(result[0]) if result[0] in BEST else len(BEST)


def card(game, art, more=None):
    """the post for a game: its title, its tags' names and its embed"""
    tested = {p: [r for r in rs if r[0] != "Untested"] for p, rs in game["results"].items()}
    main = tested.get("Wii U") or tested.get("Cemu") or [("Untested", "", "")]
    status = min(main, key=rank)[0]
    parts = []
    for platform, sign in PLATFORMS.items():
        lines = []
        for result, edition, note in sorted(game["results"].get(platform, []), key=rank):
            note = note if len(note) <= 700 else note[:699].rstrip() + "…"
            note = re.sub(r"(Playtest report) #(\d+)", rf"[\1 #\2]({REPO}/issues/\2)", note)
            lines.append(f"{STATUSES.get(result, ('•',))[0]} **{result}**{f' ({edition})' if edition else ''}" + (f"\n{note}" if note else ""))
        if lines:
            parts.append(f"### {sign} {platform}\n" + "\n".join(lines))
    embed = {"title": game["name"][:256], "description": "\n".join(parts)[:4096].strip(), "color": STATUSES.get(status, (0, 0x95A5A6))[1],
             "footer": {"text": "3DS title ID " + ", ".join(game["ids"])}}
    embed["image"] = {"url": first_source(game, art) or next((more[i] for i in game["ids"] if i in (more or {})), NO_ART)}
    return {"name": game["name"][:100], "tags": [status] + [p for p in PLATFORMS if tested.get(p)], "ids": game["ids"], "embed": embed, "unsure": more is None}


def same(a, b):
    def seen(e):
        return e.get("title"), e.get("description"), e.get("color"), (e.get("footer") or {}).get("text"), (e.get("image") or {}).get("url")
    return seen(a) == seen(b)


def own_posts(forum, me):
    """this bot's posts in the forum, the archived ones too: [(thread, its embed, its title IDs)]"""
    threads = [t for t in discord("GET", f"/guilds/{forum['guild_id']}/threads/active")["threads"] if t["parent_id"] == forum["id"]]
    before = ""
    while True:
        page = discord("GET", f"/channels/{forum['id']}/threads/archived/public?limit=100{before}")
        threads += page["threads"]
        if not page["has_more"] or not page["threads"]:
            break
        before = "&before=" + urllib.parse.quote(page["threads"][-1]["thread_metadata"]["archive_timestamp"])
    posts = []
    for thread in {t["id"]: t for t in threads}.values():
        if thread["owner_id"] != me:
            continue
        try:
            embeds = discord("GET", f"/channels/{thread['id']}/messages/{thread['id']}")["embeds"]
        except urllib.error.HTTPError as e:
            if e.code != 404:  # its first message was deleted
                raise
            continue
        ids = re.findall(r"\b[0-9A-F]{16}\b", (embeds[0].get("footer") or {}).get("text", "")) if embeds else []
        if ids:
            posts.append((thread, embeds[0], set(ids)))
    return posts


def update(cards):
    forum = discord("GET", f"/channels/{os.environ['COMPAT_FORUM_ID'].strip()}")
    if forum["type"] not in (15, 16):
        sys.exit("COMPAT_FORUM_ID is not a forum channel.")
    # "✅ Plays" in Discord is Plays here
    tags = {re.sub(r"^\W+", "", t["name"]).strip().casefold(): t["id"] for t in forum["available_tags"]}
    missing = [n for n in [*STATUSES, *PLATFORMS] if n.casefold() not in tags]
    if missing:
        sys.exit("The forum has no tag named: " + ", ".join(missing))
    ours = {tags[n.casefold()] for n in [*STATUSES, *PLATFORMS]}
    posts = own_posts(forum, discord("GET", "/users/@me")["id"])
    made = changed = 0
    for c in reversed(cards):  # the newest post is on top, so A ends up first
        wanted = [tags[n.casefold()] for n in c["tags"] if n.casefold() in tags]
        post = next((p for p in posts if p[2] & set(c["ids"])), None)
        if not post:
            discord("POST", f"/channels/{forum['id']}/threads", {"name": c["name"], "auto_archive_duration": 10080, "applied_tags": wanted,
                                                                  "message": {"embeds": [c["embed"]], "allowed_mentions": {"parse": []}}})
            made += 1
            print("New:", c["name"], c["tags"])
            time.sleep(1)
            continue
        posts.remove(post)
        thread, embed, _ = post
        picture = embed.get("image") or {}
        if c["unsure"] and c["embed"]["image"]["url"] == NO_ART and picture.get("url"):
            c["embed"]["image"] = {"url": picture["url"]}
        if picture.get("url") == c["embed"]["image"]["url"] and not picture.get("width"):
            print("Discord shows no picture for:", c["name"], picture["url"])
        change = {}
        if thread["name"] != c["name"]:
            change["name"] = c["name"]
        applied = thread.get("applied_tags", [])
        if set(applied) & ours != set(wanted):
            change["applied_tags"] = (wanted + [t for t in applied if t not in ours])[:5]  # the team's own tags stay
        text = not same(embed, c["embed"])
        if change or text:
            if thread["thread_metadata"]["archived"]:
                change["archived"] = False  # an archived post can't be edited
            if change:
                discord("PATCH", f"/channels/{thread['id']}", change)
            if text:
                discord("PATCH", f"/channels/{thread['id']}/messages/{thread['id']}", {"embeds": [c["embed"]], "allowed_mentions": {"parse": []}})
            changed += 1
            print("Updated:", c["name"], c["tags"])
    for thread, _, _ in posts:
        print("No longer in the list, left alone:", thread["name"])
    print(f"Done: {made} new, {changed} updated, {len(cards) - made - changed} unchanged.")


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    art = box_art()
    listed = games(json.loads(COMPAT.read_text(encoding="utf-8")))
    more = covers({i for g in listed if not first_source(g, art) for i in g["ids"]})
    cards = [card(g, art, more) for g in listed]
    if sys.argv[1:] == ["--test"]:
        for c in cards:
            print(f"{c['name']}  {c['tags']}{'  (no box art)' if c['embed']['image']['url'] == NO_ART else ''}")
        print(f"{len(cards)} games, {sum(c['embed']['image']['url'] != NO_ART for c in cards)} with box art (nothing posted)")
        return
    update(cards)


if __name__ == "__main__":
    main()
