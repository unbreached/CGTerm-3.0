"""Public controls from the pre-Signal working tree, snapshot 3fe143d.

Check the dispatch tables independently of the interaction tests. Keep this
manifest usable in a source release, without a Git repository.
"""
from pathlib import Path
import re
import string

src = Path(__file__).resolve().parents[1] / "src"
term = (src / "ui_term.c").read_text()
ui = (src / "ui.c").read_text()
menu = (src / "menu.c").read_text()
config = (src / "config.c").read_text()
main = (src / "cgterm.c").read_text()


def section(text, start):
    return text.split(start, 1)[1].split("\n}", 1)[0]


def check(name, expected, actual):
    missing = set(expected) - set(actual)
    if missing:
        raise SystemExit(f"{name} missing {sorted(missing)}")
    print(f"  {name} covered {len(set(expected))} original entries")


def handlers(text, name, keys):
    body = section(text, "void " + name + "(")
    check(name, keys, re.findall(r"case SDLK_(\w+)\s*:", body))


check("Main menu", string.ascii_uppercase + "?",
      re.findall(r'\{\d+,\s*"([A-Z?])"', section(term, "struct menu termmenu[]")))
handlers(ui, "ui_menukey", list(string.ascii_lowercase) + ["LALT", "RALT"])
handlers(term, "ui_metakey", list(string.ascii_lowercase) + ["LALT", "RALT"])
if "keysym->unicode == '?'" not in section(term, "void ui_metakey("):
    raise SystemExit("Missing layout-independent help")
handlers(term, "ui_selectdirkey",
         "BACKSPACE DELETE DOWN ESCAPE F2 HOME KP_ENTER LEFT RETURN RIGHT SPACE UP c d i l r v x".split())
handlers(term, "ui_xferkey", "1 ESCAPE KP_ENTER RETURN c m p r s w x z".split())
handlers(ui, "ui_bookmarkkey", "BACKSPACE DELETE DOWN EQUALS ESCAPE KP_ENTER LEFT PLUS RETURN RIGHT UP a d e n q".split())
check("Options", "S +/- D R Z L A T C E 8 W M".split(),
      re.findall(r'menu_opt_row\(lx, yy, "([^"]+)"', section(menu, "int menu_options(")))
check("Options actions", "s+-drzlatce8wm",
      re.findall(r"case '(.)':", section(term, "int ui_apply_option(")))
check("Configuration", """autozmodem bookmark bookmarkfile case charset columns debug dldir fullscreen
      host keyboard lastdirection lastprotocol localecho logfile menufont modem musicvolume port
      receivedelay reconnect screendir senddelay seqdir smoothscale sound splash splashfont statusline
      termmode transferlog xferdir zoom""".split(),
      re.findall(r'strcmp\(key, "([^"]+)"', section(config, "signed int cfg_readconfig(")))
opts = re.search(r'getopt\(argc, argv, "([^"]+)"', main).group(1)
flags = re.findall(r".:?", "r:d:z:k:o:fs48lbV")
check("CLI flags and arguments", flags, re.findall(r".:?", opts))
check("CLI handlers", [f[0] for f in flags], re.findall(r"case '(.)':", section(main, "int main(")))
