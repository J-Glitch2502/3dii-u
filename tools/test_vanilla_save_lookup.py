"""Check the production separate-title save lookup against synthetic storage paths."""
from pathlib import Path
import subprocess
import sys
import tempfile

from test_vertex_cache import function

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / 'tools/win'))
import build3ds

source = (root / 'port/wiiu/quota_growth.cpp').read_text(encoding='utf-8')
harness = r'''
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>
using u32 = uint32_t; using u64 = uint64_t;
struct Client {};
struct FSADirectoryEntry { std::string name; };
static std::set<std::string> folders;
static std::vector<FSADirectoryEntry> apps;
static u64 OSGetTitleID() { return 0x000500001c123400ull; }
static bool is_folder(Client &, const std::string &p) { return folders.count(p); }
static bool list_folder(Client &, const std::string &, std::vector<FSADirectoryEntry> &out) { out = apps; return !apps.empty(); }
''' + function(source, 'std::string vanilla_folder(') + r'''
int main() {
    Client c;
    const std::vector<u64> titles{OSGetTitleID(), 0x000500001d123400ull, 0x000500003d001234ull};
    const std::string tail = "80000011/save/0004000000123400";
    const std::string usb = "/vol/storage_usb01/usr/save/00050000/1d123400/user/";
    const std::string mlc = "/vol/storage_mlc01/usr/save/00050000/1d123400/user/";
    const std::string common = "common/save/0004000000123400";
    folders = {usb + common + "/savedata", mlc + tail + "/savedata"};
    assert(vanilla_folder(c, titles, "Game", tail) == mlc + tail);
    folders.erase(mlc + tail + "/savedata");
    assert(vanilla_folder(c, titles, "Game", tail) == usb + common);
    assert(vanilla_folder(c, titles, "Game", common) == usb + common);
    folders = {"/vol/storage_mlc01/usr/save/00050000/3d001234/user/" + common + "/savedata"};
    assert(vanilla_folder(c, titles, "Game", tail).find("3d001234") != std::string::npos);
    const std::string card = "/vol/external01/wiiu/apps/save/";
    apps = {{"Other"}, {"Title (Game)"}};
    folders = {card + "Other/" + common + "/savedata", card + "Title (Game)/" + common + "/savedata"};
    assert(vanilla_folder(c, titles, "Game", tail) == card + "Title (Game)/" + common);
    folders.insert(card + "Other/" + tail + "/savedata");
    assert(vanilla_folder(c, titles, "Game", tail) == card + "Other/" + tail);
    folders = {"/vol/storage_usb01/usr/save/00050000/1c123400/user/" + tail + "/savedata"};
    assert(vanilla_folder(c, titles, "Game", tail).empty());
    std::puts("Vanilla save lookup: account priority, legacy common, Homebrew and self exclusion passed");
}
'''
with tempfile.TemporaryDirectory(prefix='vanilla-save-lookup-') as tmp:
    cpp, exe = Path(tmp) / 'test.cpp', Path(tmp) / ('test' + build3ds.EXE)
    cpp.write_text(harness, encoding='utf-8')
    subprocess.run([*build3ds.HOST_CXX, '-std=c++20', '-O1', '-static', str(cpp), '-lpthread', '-o', str(exe)], check=True)
    subprocess.run([str(exe)], check=True)
