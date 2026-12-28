"""The web page: current save, conflicts, consoles and history. No scripts."""
from datetime import datetime
from html import escape
from pathlib import Path
from urllib.parse import quote

from .save import describe
from .text import TEXTS

ICON = "data:image/svg+xml," + quote(Path(__file__).with_name("icon.svg").read_text())
STYLE = """
:root{color-scheme:dark}*{box-sizing:border-box}
body{margin:0;background:#101c22;color:#fbeed3;font:1rem/1.5 system-ui,sans-serif}
header,main{max-width:64rem;margin:auto;padding:1.5rem 1rem}header{display:flex;align-items:center;gap:.9rem}
h1{font-size:1.75rem;line-height:1;margin:0}header span{margin-left:auto}h2{font-size:1.25rem;margin:2.5rem 0 1rem}
h3{font-size:1.0625rem;margin:0}p{margin:0}ul{list-style:none;margin:0;padding:0}
.notice{color:#ffd27a;margin-bottom:1rem;max-width:60ch}
.cards{display:grid;gap:1rem;grid-template-columns:repeat(auto-fit,minmax(min(100%,18rem),1fr))}
.card{background:#1d323c;border-radius:.5rem;padding:1.25rem}.card.waiting{outline:2px solid #e58440}
.dim{color:#b9c4c0}.save{margin-top:.75rem}.save strong{display:block}
.actions{display:flex;flex-wrap:wrap;align-items:center;gap:.5rem 1.25rem;margin-top:1rem}form{margin:0}
button{font:inherit;font-weight:600;border:0;border-radius:.375rem;padding:.6rem 1rem;background:#ffd27a;color:#101c22;cursor:pointer}
button:hover{background:#ffe0a3}a{color:#ffd27a;padding:.6rem 0}:focus-visible{outline:3px solid #fbeed3;outline-offset:2px}
.rows>li{border-top:1px solid #35505c;padding:1rem 0;display:flex;flex-wrap:wrap;gap:.5rem 2rem;justify-content:space-between}
.rows .save{margin-top:.25rem}.rows .actions{margin:0}.rows button{background:#35505c;color:#fbeed3}
"""


def _details(version, text):
    items = []
    for slot in describe(version.gci):
        when = f"{slot.saved:%Y-%m-%d %H:%M}" if slot.saved else text["unknown_date"]
        played = f"{slot.played // 3600}:{slot.played // 60 % 60:02}"
        items.append(f'<div class="save"><strong>{escape(text["slot"].format(slot.number, slot.name))}</strong>'
                     f'{text["hearts"].format(slot.hearts)}, {text["rupees"].format(slot.rupees)}, '
                     f'{text["played"].format(played)}<br>{text["saved"].format(when)}</div>')
    return "".join(items)


def page(config, versions, consoles, seen):
    text, shown = TEXTS[config.language], versions[0].n if versions else 0

    def moment(seconds):
        return f"{datetime.fromtimestamp(seconds, config.timezone):%Y-%m-%d %H:%M}"

    def source(version):
        return escape(text["from"].format(console=version.console, date=moment(version.received)))

    def actions(version, label):
        button = "" if version.current and not waiting else (
            f'<form method="post" action="/choose"><input type="hidden" name="version" value="{version.hash}">'
            f'<input type="hidden" name="shown" value="{shown}"><button title="{text["chosen"]}">{label}</button></form>')
        return (f'<div class="actions">{button}<a href="/save/{version.hash}.gci" download>{text["download"]}</a>'
                "</div>")

    waiting = [v for v in versions if v.pending]
    top = [v for v in versions if v.current] + waiting
    cards = "".join(f'<li class="card{" waiting" if v.pending else ""}"><h3>{text["waiting" if v.pending else "current"]}</h3>'
                    f'<p class="dim">{source(v)}</p>{_details(v, text)}{actions(v, text["use"])}</li>' for v in top)
    rows = "".join(f'<li><div><p>{source(v)}</p>{_details(v, text)}</div>{actions(v, text["back"])}</li>'
                   for v in versions if v not in top)
    names = "".join(f'<li><span>{escape(name)}</span><span class="dim">{moment(seen[name]) if name in seen else text["never"]}'
                    "</span></li>" for name in consoles)
    notice = f'<p class="notice" role="status">{text["conflict"]}</p>' if waiting else ""
    body = f'{notice}<ul class="cards">{cards}</ul>' if top else f"<p>{text['empty']}</p>"
    body += f'<h2>{text["consoles"]}</h2><ul class="rows">{names}</ul>' if names else ""
    body += f'<h2>{text["history"]}</h2><ul class="rows">{rows}</ul>' if rows else ""
    return (f'<!DOCTYPE html><html lang="{config.language}"><meta charset="utf-8"><title>Dusksync</title>'
            f'<meta name="viewport" content="width=device-width"><link rel="icon" href="{ICON}"><style>{STYLE}</style>'
            f'<header><img src="{ICON}" width="44" height="44" alt=""><h1>Dusksync</h1><span class="dim">{config.region}</span></header><main>{body}</main></html>')
