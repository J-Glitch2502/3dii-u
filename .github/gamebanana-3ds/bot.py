"""Post GameBanana-mods voor 3DS-games in een Discord-forum via een webhook.

Ongeveer 6 posts per dag, verspreid: telkens de nieuwste mod die nog niet gepost is,
en als er geen nieuwe is een populaire oudere.

python bot.py             post een mod als het weer tijd is
python bot.py --post-one  post er nu een, zonder te wachten
python bot.py --test 3    toon de nieuwe mods van de laatste 3 dagen en een paar oudere, post niets

Elke mod wordt een eigen forumpost. Eindigt de webhook-URL op ?thread_id=<id>,
dan komen alle mods als berichten in die ene thread.
"""
import json, os, random, re, sys, time, urllib.error, urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
STATE = Path(os.environ.get("GAMEBANANA_STATE") or HERE / "state.json")
WEBHOOK, GAMES, TAGS = HERE / "webhook.txt", HERE / "games_3ds.txt", HERE / "tags.txt"
SITE = "https://gamebanana.com/apiv11/"
API = SITE + "Mod/Index?_nPage={}&_nPerpage=50&_sSort=Generic_Newest"
POPULAR = SITE + "Mod/Index?_nPage=1&_nPerpage=50&_sSort=Generic_MostLiked&_aFilters%5BGeneric_Game%5D={}"
INTERVAL = 235 * 60  # tijd tussen twee posts; met een run per kwartier wordt dat 4 uur, dus 6 per dag
NEW = 3 * 86400      # zo lang telt een mod als nieuw
DELAY = 3600         # pas na een uur posten, zodat een label voor 18+ nog kan volgen
MAX_PAGES = 200      # ongeveer 3 weken aan mods
HEADERS = {"User-Agent": "gamebanana-3ds-feed/1.0", "Content-Type": "application/json"}

# Vangnet voor NSFW-mods zonder label ("Naked Snake" is een personage).
NSFW = re.compile(r"\b(nsfw|nudes?|nudity|naked(?! snake)|topless|thicc|busty|lingerie|bikinis?|uncensor\w*|hentai|ecchi|porn\w*|lewds?|sex|sexy|sexual|r-?18)\b|\b18\+", re.I)

# Soort mod -> forumtag. De eerste regel die past wint; "titel" kijkt ook naar de naam van de mod.
KINDS = [
    # Ook een taal in de titel telt, behalve bij stemmen ("Japanese Voice") en de meme "Italian Brainrot".
    ("Translation", "titel", r"translat|tradu[cçz]|localization|übersetzung|перевод|русификатор|\b(yama|undub"
     r"|pt-?br|español|espanol|castellano|català|português|portugues|français|francais|deutsch|italiano|nederlands"
     r"|polski|türkçe|turkce|русский|українська|(spanish|portuguese|brazilian|french|german|italian|dutch|russian"
     r"|ukrainian|turkish|arabic|chinese|korean|vietnamese|indonesian|catalan)(?! (voice|brainrot|dub)))\b"),
    ("Music & Sound", "titel", r"\b(music|sounds?|audio|voices?|songs?|soundtrack|ost|bgm|covers?)\b"),
    ("Textures", "titel", r"\btextures?\b"),
    ("Levels & Tracks", "soort", r"\b(maps?|tracks?|levels?|stages?|courses?|public works|house)\b"),
    ("Textures", "soort", r"texture|\b(huds?|guis?|ui|effects|items?|clothes|hats?|wig|karts?|wings|flowers|portraits)\b"),
    ("Characters", "soort", r"\b(skins?|characters?|villagers?)\b"),
    ("Gameplay", "soort", r"code|gameplay|mechanics|quality of life|animations?"),
]

MARIO_KART_7 = 5955
# "Non-replacer" is een extra personage, en dat kan alleen met CTGP-7.
CTGP = re.compile(r"ctgp|ctpg|chpack|non-?\s?replacer|mystuff", re.I)


def request(url, body=None):
    data = None if body is None else json.dumps(body).encode()
    for attempt in range(5):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, data, HEADERS), timeout=30) as r:
                raw = r.read()
            return json.loads(raw) if raw else None
        except urllib.error.HTTPError as e:
            if attempt == 4 or (e.code != 429 and e.code < 500):
                raise
            wait = e.headers.get("Retry-After", "")
            time.sleep(min(float(wait), 60) if re.fullmatch(r"[\d.]+", wait) else 2 ** attempt)
        except (urllib.error.URLError, TimeoutError):
            # Een post niet herhalen als onduidelijk is of hij al aankwam.
            if body is not None or attempt == 4:
                raise
            time.sleep(2 ** attempt)


def load_games():
    lines = (l.strip() for l in GAMES.read_text(encoding="utf-8").splitlines())
    return {int(l.split()[0]) for l in lines if l and not l.startswith("#")}


def load_tags():
    """Forumtags uit tags.txt: {naam: id}."""
    if not TAGS.exists():
        return {}
    lines = (l.split(maxsplit=1) for l in TAGS.read_text(encoding="utf-8-sig").splitlines())
    return {l[1].strip(): l[0] for l in lines if len(l) == 2 and l[0].isdigit()}


def tag_names(m):
    category = " ".join((m.get(k) or {}).get("_sName") or "" for k in ("_aRootCategory", "_aSubCategory"))
    for name, where, pattern in KINDS:
        if re.search(pattern, f"{category} {m['_sName']}" if where == "titel" else category, re.I):
            return [name, "Untested"]
    return ["Untested"]


def is_safe(m):
    # GameBanana zet mods met naakt of seks op "warn" of "hide", nooit op "show".
    return m.get("_sInitialVisibility") == "show" and not NSFW.search(m["_sName"])


def needs_ctgp(m):
    """Mods voor CTGP-7 (Mario Kart 7) werken niet met 3Dii U. Vaak staat dat niet in de titel, wel in de tekst of de zip."""
    if m["_aGame"]["_idRow"] != MARIO_KART_7:
        return False
    try:
        page = request(f"{SITE}Mod/{m['_idRow']}/ProfilePage")
        about = [m["_sName"], m.get("_aRootCategory"), m.get("_aSubCategory")]
        about += [page.get(k) for k in ("_sDescription", "_sText", "_aFiles", "_aTags", "_aRequirements")]
        if CTGP.search(json.dumps(about, ensure_ascii=False)):
            return True
        files = [request(f"{SITE}File/{f['_idRow']}") for f in page.get("_aFiles") or []]
        return bool(CTGP.search(json.dumps([f.get("_aArchiveFileTree") for f in files], ensure_ascii=False)))
    except urllib.error.HTTPError:
        return True  # niet te controleren, dus liever een andere mod


def new_mods(since, games):
    """3DS-mods toegevoegd na `since`, oudste eerst."""
    found = {}
    for page in range(1, MAX_PAGES + 1):
        records = request(API.format(page))["_aRecords"]
        for m in records:
            game = m.get("_aGame") or {}
            is_3ds = game.get("_idRow") in games or re.search(r"\b3ds\b", game.get("_sName", ""), re.I)
            if is_3ds and is_safe(m) and m["_tsDateAdded"] >= since:
                found[m["_idRow"]] = m
        if not records or records[-1]["_tsDateAdded"] < since:
            break
        time.sleep(0.5)
    else:
        print("Let op: te lang niet gedraaid, de oudste mods zijn overgeslagen.")
    return sorted(found.values(), key=lambda m: m["_tsDateAdded"])


def old_mod(games, posted):
    """Een oudere mod uit de populairste van een paar willekeurige games; meer likes geeft meer kans."""
    ids = random.sample(sorted(games), len(games))
    for start in range(0, len(ids), 8):
        pool = []
        for game in ids[start:start + 8]:
            pool += [m for m in request(POPULAR.format(game))["_aRecords"] if is_safe(m) and m["_idRow"] not in posted]
        while pool:
            m = random.choices(pool, [(m.get("_nLikeCount") or 0) + 1 for m in pool])[0]
            if not needs_ctgp(m):
                return m
            pool.remove(m)


def message(m):
    game, user = m["_aGame"], m.get("_aSubmitter") or {}
    embed = {
        "title": m["_sName"][:256],
        "url": m["_sProfileUrl"],
        "color": 0xCE1126,
        "author": {"name": game["_sName"][:256], "url": game["_sProfileUrl"]},
        "footer": {"text": f"GameBanana • {user.get('_sName', 'onbekend')}"[:2048]},
        "timestamp": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime(m["_tsDateAdded"])),
    }
    if game.get("_sIconUrl"):
        embed["author"]["icon_url"] = game["_sIconUrl"]
    category = (m.get("_aRootCategory") or {}).get("_sName")
    if category:
        embed["description"] = category
    images = (m.get("_aPreviewMedia") or {}).get("_aImages") or []
    if images:
        embed["image"] = {"url": f"{images[0]['_sBaseUrl']}/{images[0].get('_sFile530') or images[0]['_sFile']}"}
    return {"embeds": [embed], "allowed_mentions": {"parse": []}}


def post(hook, m):
    body = message(m)
    if "thread_id=" not in hook:
        body["thread_name"] = f"{m['_aGame']['_sName']} | {m['_sName']}"[:100]
        tags = load_tags()
        body["applied_tags"] = [tags[n] for n in tag_names(m) if n in tags]
    # wait=true: Discord antwoordt pas als het bericht er echt staat, en meldt anders een fout.
    url = hook + ("&" if "?" in hook else "?") + "wait=true"
    try:
        request(url, body)
    except urllib.error.HTTPError as e:
        # Bijvoorbeeld een verwijderde tag: dan liever zonder tags dan helemaal niet.
        if e.code != 400 or not body.get("applied_tags"):
            raise
        print("Let op: Discord weigert de tags, controleer tags.txt.")
        request(url, {**body, "applied_tags": []})
    print("Gepost:", m["_sName"], m["_sProfileUrl"])


def save(state):
    tmp = STATE.with_suffix(".tmp")
    tmp.write_text(json.dumps(state), encoding="utf-8")
    os.replace(tmp, STATE)


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    games, now = load_games(), int(time.time())
    if sys.argv[1:2] == ["--test"]:
        days = float(sys.argv[2]) if len(sys.argv) > 2 else 3
        mods = new_mods(now - days * 86400, games)
        for m in mods + [old_mod(games, []) for _ in range(3)]:
            print(f"[{m['_aGame']['_sName']}] {m['_sName']}  {m['_sProfileUrl']}  {', '.join(tag_names(m))}{'  (CTGP-7, overgeslagen)' if needs_ctgp(m) else ''}")
        print(f"{len(mods)} 3DS-mods in {days:g} dagen, plus 3 oudere (niets gepost)")
        return
    hook = os.environ.get("GAMEBANANA_WEBHOOK", "").strip()
    if not hook and WEBHOOK.exists():
        hook = WEBHOOK.read_text(encoding="utf-8-sig").strip()
    if not hook:
        sys.exit("Zet eerst de webhook-URL van je channel in webhook.txt of GAMEBANANA_WEBHOOK")
    state = json.loads(STATE.read_text(encoding="utf-8")) if STATE.exists() else {}
    posted, wait = state.get("posted", []), state.get("last", 0) + INTERVAL - now
    if wait > 0 and sys.argv[1:2] != ["--post-one"]:
        print(f"Nog niet aan de beurt, volgende post over {wait // 60} minuten.")
        return
    fresh = [m for m in new_mods(now - NEW, games) if m["_idRow"] not in posted and m["_tsDateAdded"] <= now - DELAY]
    new = next((m for m in reversed(fresh) if not needs_ctgp(m)), None)
    m = new or old_mod(games, posted)
    if not m:
        sys.exit("Geen geschikte mod gevonden.")
    print("Nieuwe mod" if new else "Geen nieuwe mods, dus een oudere")
    post(hook, m)
    save({"posted": (posted + [m["_idRow"]])[-20000:], "last": now})


if __name__ == "__main__":
    main()
