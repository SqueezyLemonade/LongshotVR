"""The 3D title (the VR menu's Title Screen at 3D): a live map behind the title, made from YOUR copy of the game as a mod.

    python build_title3d.py <romfs> <mod folder> [--scene KokiriForest_Child]
        (nx2/make_game.py runs it at each build: <game>/romfs  <game>/mods/-vr-title-3d; the leading '-' keeps it off, and
        host/mods.c turns that one folder on while the Title Screen row is 3D)

Two sequence files, both written from the player's own (vr/title3d/ainb.py, edited in place; nothing is inserted):
- Sequence/VrTitleScene.module.ainb, made from the game's ChangeBancOnMain.module (a sequence that runs a module, then
  ChangeBanc.module, then clears a game data string, then another module), so that it runs, in order:
      SeqOneShotSetValidAutoSave(IsValid=False)        (was PrepareScreensOfLoading.module: no loading screen at the title)
      ChangeBanc.module(BancParam=<scene>, IsTitle=True (no boot event), IsNeedResidentActors=False (no Link),
                        MainLayerVisible=True, the rest as Opening.module, the title's own map load for a new game)
      CloseLoadingFade.module(IsSkipMainLayerVisible=False)   (was the clean-up of Sequence_ReservedNextBanc: the load finished
                                                        as a map change finishes it, which IsTitle's AfterChangeBanc leaves out)
      OpenTitle.module                                  (was AfterEvent.module: the title's buttons, then its Scenery opened)
  Autosave is off before the map loads: ChangeBanc's arrival (AfterChangeBanc) asks for an autosave, and BeforeTitle turns
  autosave on only after the title is up, as it always did.
- Sequence/BeforeTitle*.module.ainb (every variant the game has: the game's FileEntry table sends BeforeTitle to
  BeforeTitle.110), its OpenTitle.module call made a VrTitleScene.module call. Its Title_Background event (the movies and,
  it seems, the music) is kept.
- Event/EventSetting/EventSettingComponentList/Dm_Title and Dm_Title_0005 (BYML, vr/title3d/byml.py): the title's own event
  settings, NonEventMemberSetting None (no pause or hide of the world) and the movies' EventPlayEnvSetting the game's
  one-flag OnlyDisableWaitStableAroundOnRestore: they apply when the host asks for the title's event again
  (vr/camera/view_host.c oot_vr_title_event_again). Only the title's lists: every other event keeps its own.
The scene is a GameBancParam name (Work/Banc/GameBancParam/<scene>.game__banc__GameBancParam.gyml, as ChangeBancOnMain
builds it).

Each file is checked against what this was written for (node names and inputs): a game version whose files differ stops
here with what differs, and nothing is written. Nothing here is the game's: the mod is made on your PC from your files and is
not part of the repository.
"""
import argparse
import hashlib
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ainb  # noqa: E402
import byml  # noqa: E402

NAME = "VrTitleScene.module"
TEMPLATE = "Sequence/ChangeBancOnMain.module.ainb"
SEQUENCE = "Sequence"
# (ChangeBanc.module's inputs as Opening.module gives them, but for the three the title needs)
CHANGE_BANC = {
    # (IsEnableFastLoad: the game's own fast load, LoadBanc's FastLoadOn: the CPU's fast-load mode and only the 3D layer's
    # background drawn while the map loads. Off, the title's map loaded while drawn in stereo, about 19 s from the view's
    # hold to the logo, the hub's lg1 1 Dec; the load is hidden behind our black anyway)
    "IsDeleteResidentActorsBeforeDestroyBanc": True, "IsEnableFastLoad": True, "IsLoadFromSaveData": False,
    "IsNeedResidentActors": False, "IsOverrideCancelSleepRot": False, "IsOverrideTraverseBasePos": False,
    "IsReleaseGameOverPause": False, "IsReleaseWarpPause": False, "IsTitle": True, "MainLayerVisible": True,
    "ShouldMeasureLoadTime": False,
}


class Differs(Exception):
    pass


def expect(cond, what):
    if not cond:
        raise Differs(what)


def new_guid(tag):
    return hashlib.sha256(("LongshotVR " + tag).encode()).digest()[:16]


def scene_module(template, scene, used_ids, traverse=None):
    """VrTitleScene.module from the player's ChangeBancOnMain.module (bytes in, bytes out). traverse: the viewpoint's eye, the
    map's streaming and LOD centre at the load (ChangeBanc's IsOverrideTraverseBasePos and OverrideTraversePos: with no Link,
    the user saw low-detail terrain and missing hills around viewpoints away from the map's start, 1 Dec)"""
    f = ainb.Ainb(template)
    names = [n.name for n in f.nodes]
    expect(f.file_name == "ChangeBancOnMain.module", "the template is %s" % f.file_name)
    expect(names == ["SeqQueryGetNonStructGameDataString64", "ChangeBanc.module", "SeqQueryGenericConcatString",
                     "SeqOneShotSetNonStructGameDataString64", "", "PrepareScreensOfLoading.module", "",
                     "AfterEvent.module"], "ChangeBancOnMain's nodes: %s" % names)
    expect(f.commands[0].main == 4, "ChangeBancOnMain's root is #%d" % f.commands[0].main)
    # (the order: #4 runs #5 then #6; #6 runs #1, #3, #7)
    expect([n.n.type for n in f.nodes] == [0, 0, 0, 0, 2, 0, 2, 0], "ChangeBancOnMain's node types")
    f.file_name = NAME
    # 1. autosave off, where the loading screens were asked for: a one-shot, its one bool input IsValid, and the
    # ExecuteEveryFrame property #3 (a one-shot of the same kind) already has
    auto, one_shot = f.nodes[5], f.nodes[3]
    expect([x.name for x in f.inputs(5, "bool")] == ["IsLongFade", "IsNoIcon", "IsPlayLoadingFade"], "#5's inputs")
    expect([f.strings.at(e.name_off) for e in f.prop_entries(3, "bool")] == ["ExecuteEveryFrame"], "#3's properties")
    expect(not any(f.inputs(5, t) for t in ainb.TYPES if t != "bool"), "#5 has other inputs")
    auto.name = "SeqOneShotSetValidAutoSave"
    auto.n.flags = one_shot.n.flags
    first = f.inputs(5, "bool")[0]
    first.rename("IsValid")
    first.set_imm(False)
    p = auto.params
    b = p.io_range("bool")
    p.set_io_range("bool", b[0], 1, b[2], b[3])
    p.set_prop_range("bool", *one_shot.params.prop_range("bool"))
    # 2. the map load
    got = {x.name for x in f.inputs(1, "bool")}
    expect(got == set(CHANGE_BANC), "ChangeBanc's bool inputs: %s" % sorted(got ^ set(CHANGE_BANC)))
    for k, v in CHANGE_BANC.items():
        f.input(1, "bool", k).set_imm(v)
    if traverse is not None:
        expect(f.input(1, "vec3", "OverrideTraversePos").imm is not None, "ChangeBanc's OverrideTraversePos is not an immediate")
        f.input(1, "bool", "IsOverrideTraverseBasePos").set_imm(True)
        f.input(1, "vec3", "OverrideTraversePos").set_imm(tuple(float(x) for x in traverse))
    expect(f.input(1, "string", "BancParam").e.src == 2, "BancParam is not #2's")
    concat = f.input(2, "string", "Input1")
    expect(concat.e.src == 0 and f.input(2, "string", "Input0").imm == "Work/Banc/GameBancParam/" and
           f.input(2, "string", "Input2").imm == ".game__banc__GameBancParam.gyml", "#2's inputs")
    concat.set_imm("", like=f.input(2, "string", "Input0"))   # (the map's name: set last, below, at the pool's end)
    expect(f.nodes[2].params.plug(4)[0] == 1, "#2's input plug")
    f.nodes[2].params.set_plug_count(4, 0)   # (no more #0 to ask)
    # 3. the map's load finished as a map change finishes it: CloseLoadingFade.module (the world manager told the load is done,
    # SeqOneShotDoneLoadingWorldMgr; the map's Scenery opened; the main layer shown). AfterChangeBanc runs it only on the
    # branches IsSkipBootEvent (IsTitle) leaves out (its #75 and #70), and without it the world's clock and light stayed as at
    # the load (headless 1 Dec: outdoor maps washed out or white, the hour set seen nowhere). #3 (the clean-up of
    # Sequence_ReservedNextBanc, nothing at the title) becomes that call; its one bool input is #5's spare second entry
    clean = f.nodes[3]
    expect(clean.name == "SeqOneShotSetNonStructGameDataString64", "#3 is %s" % clean.name)
    spare_base = auto.params.io_range("bool")[0] + 1   # (#5's entries: IsValid, then the two it no longer reads)
    spare = ainb.Input(f, "bool", f.ins["bool"][spare_base])
    expect(spare.name == "IsNoIcon", "#5's second bool entry is %s" % spare.name)
    clean.name = "CloseLoadingFade.module"
    clean.n.flags = f.nodes[7].n.flags   # (a module call's, as AfterEvent's)
    cp = clean.params
    for t in ainb.TYPES:
        b_ = cp.io_range(t)
        cp.set_io_range(t, b_[0], 0, b_[2], 0)
        cp.set_prop_range(t, cp.prop_range(t)[0], 0)
    cp.set_io_range("bool", spare_base, 1, cp.io_range("bool")[2], 0)
    spare.rename("IsSkipMainLayerVisible")
    spare.set_imm(False)
    # 4. the title after it
    f.nodes[7].name = "OpenTitle.module"
    # (the modules it calls: ChangeBanc and OpenTitle; PrepareScreensOfLoading is called no more)
    expect([f.strings.at(m.path_off) for m in f.modules] == ["ChangeBanc.module.ainb", "PrepareScreensOfLoading.module.ainb",
                                                            "AfterEvent.module.ainb"], "ChangeBancOnMain's module table")
    f.modules[1].path_off = f.strings.offset("OpenTitle.module.ainb")
    f.modules[2].path_off = f.strings.offset("CloseLoadingFade.module.ainb")
    f.module_count = 3
    # (its own identity: the module id each file has (one per module, the same in a version's variant) and new GUIDs, so
    # nothing of ChangeBancOnMain's is taken for it)
    at = f.header[28]
    mid = ainb.murmur3(NAME.encode())
    while mid in used_ids:
        mid = (mid + 1) & 0xFFFFFFFF
    f.commands[0].guid = new_guid(NAME + " command")
    for i, n in enumerate(f.nodes):
        n.n.guid = new_guid("%s node %d" % (NAME, i))
    # (the map's name the last string, a fixed MAP_FIELD wide with its filler, so the variants for other maps differ from each
    # other only inside it and in OverrideTraversePos: the host merges another map's variant into the kept scene's memory, and
    # a variant whose other offsets moved froze the title, the user's rtt-shadow-freeze 1 Dec)
    concat.e.value = struct.pack("<I", f.strings.append_fixed(scene, MAP_FIELD))
    out = bytearray(f.write())
    struct.pack_into("<I", out, at, mid)
    return bytes(out)


def before_title(data):
    """A BeforeTitle variant whose OpenTitle.module call is VrTitleScene.module's"""
    f = ainb.Ainb(data)
    expect(f.file_name == "BeforeTitle.module", "the file is %s" % f.file_name)
    i = f.node_index("OpenTitle.module")
    expect(f.nodes[i].n.type == 0 and not any(f.inputs(i, t) for t in ainb.TYPES), "OpenTitle's call has inputs")
    expect(any(n.name == "SeqOneShotRequestEvent" and f.input(k, "string", "EventName").imm == "Title_Background"
               for k, n in enumerate(f.nodes)), "BeforeTitle has no Title_Background event")
    f.nodes[i].name = NAME
    f.module_entry("OpenTitle.module.ainb").path_off = f.strings.offset(NAME + ".ainb")
    return clear_boot_event_first(f.write())


def clear_boot_event_first(data):
    """BeforeTitle's sequence [SeqOneShotFinishStartupLogo, VrTitleScene, SeqOneShotSetNonStructGameDataString64
    (Sequence_ReservedBootEventName = "")] made [.., the clear, VrTitleScene]: the reserved boot event (Title_Background) emptied
    before our scene's ChangeBanc, whose AfterChangeBanc keeps requesting the reserved boot event and waits for its start. The
    stock title loads no map there; ours waited about 19 s for an event that never starts, the logo that late (the hub's lg1,
    lg4, 1 Dec). The two plugs' target words swapped in the written file"""
    f = ainb.Ainb(data)
    call, clear = f.node_index(NAME), None
    for k, n in enumerate(f.nodes):
        if n.name == "SeqOneShotSetNonStructGameDataString64" and \
                f.input(k, "string", "GameDataFullName").imm == "Sequence_ReservedBootEventName":
            clear = k
    expect(clear is not None, "BeforeTitle's clean-up of Sequence_ReservedBootEventName")
    # (the sequence with our call just before the clean-up: [19, 9, 10] in BeforeTitle.110, [19, 26, 9, 10] in BeforeTitle)
    found = [(k, j) for k, n in enumerate(f.nodes) if n.n.type == 2
             for j, (a, b) in enumerate(zip(f.plug_targets(k, 2), f.plug_targets(k, 2)[1:])) if (a, b) == (call, clear)]
    expect(len(found) == 1, "BeforeTitle's sequence [.., VrTitleScene, the clean-up]: %s" % found)
    k, j = found[0]
    count, base = f.nodes[k].params.plug(2)
    at = f.nodes[k].n.param + 0xA4
    body = [struct.unpack_from("<I", data, at + 4 * (base + i))[0] for i in range(count)]
    out = bytearray(data)
    struct.pack_into("<I", out, body[j], clear)
    struct.pack_into("<I", out, body[j + 1], call)
    expect(ainb.Ainb(bytes(out)).plug_targets(k, 2)[j:j + 2] == [clear, call], "the swap")
    return bytes(out)


TITLE_ARCHIVE = "UI/Layout2Archive/Title.Product.100.Nin_Ounce_NVN2.blarc.zs"
TITLE_IN_FRAMES = 1110   # (Title_00's In: 18.5 s at 60 fps, an empty timeline the logo waits out)
TITLE_IN_NOW = 444       # (60% less: 7.4 s)


def title_layout(romfs):
    """The title screen's layout archive with Title_00's In animation cut from 1110 frames to 444. The hub's lg7 timeline (1 Dec):
    nothing in the sequences or the world changes after the view holds, yet the logo came 19.6 s later; Title_00.buil's In is
    an empty 1110-frame timeline (no curves: a wait timed to the stock movie's logo cue) that the screen plays out before the
    logo. Its record: the frame count (u32) 8 bytes before the u32 offset of its name ("In") in the layout's string pool, and
    the same count again further in the record (its end). The archive is otherwise as read, compressed again with the
    dictionary it was read with; its size unchanged. Not the player's layout as written for: left out (the logo as before)"""
    import zstandard
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools", "generate"))
    from game_files import GameFiles
    g = GameFiles(romfs)
    path = os.path.join(romfs, TITLE_ARCHIVE)
    if not os.path.exists(path):
        return {}
    raw = open(path, "rb").read()
    arc, dict_used = None, None
    try:
        arc = zstandard.ZstdDecompressor().decompress(raw, max_output_size=1 << 28)
    except zstandard.ZstdError:
        for d in g.dictionaries():
            try:
                full = zstandard.ZstdCompressionDict(d, dict_type=zstandard.DICT_TYPE_FULLDICT)
                arc, dict_used = zstandard.ZstdDecompressor(dict_data=full).decompress(raw, max_output_size=1 << 28), full
                break
            except zstandard.ZstdError:
                continue
    if arc is None or arc[:4] != b"SARC":
        print("title 3D: the title's layout not read: its logo as before", file=sys.stderr)
        return {}
    hl = struct.unpack_from("<H", arc, 4)[0]
    data_off = struct.unpack_from("<I", arc, 0xc)[0]
    n = struct.unpack_from("<H", arc, hl + 6)[0]
    fnt = hl + 12 + 16 * n + 8
    out = bytearray(arc)
    done = False
    for i in range(n):
        _, attr, s, e = struct.unpack_from("<IIII", arc, hl + 12 + 16 * i)
        name = arc[fnt + (attr & 0xFFFF) * 4:].split(b"\0")[0]
        if name != b"Title_00.buil":
            continue
        s, e = data_off + s, data_off + e
        lay = arc[s:e]
        # (the In record: a u32 name offset pointing at "In\0", the frame count 8 bytes before it)
        for o in range(8, len(lay) - 0x70, 4):
            ref = struct.unpack_from("<I", lay, o)[0]
            if ref + 3 > len(lay) or lay[ref:ref + 3] != b"In\0" or struct.unpack_from("<I", lay, o - 8)[0] != TITLE_IN_FRAMES:
                continue
            struct.pack_into("<I", out, s + o - 8, TITLE_IN_NOW)
            for k in range(o, o + 0x70, 4):   # (its end frame, the same count)
                if struct.unpack_from("<I", lay, k)[0] == TITLE_IN_FRAMES:
                    struct.pack_into("<I", out, s + k, TITLE_IN_NOW)
            done = True
            break
    if not done:
        print("title 3D: Title_00's In animation not found as written for (%d frames): its logo as before" % TITLE_IN_FRAMES, file=sys.stderr)
        return {}
    c = zstandard.ZstdCompressor(level=19, dict_data=dict_used) if dict_used else zstandard.ZstdCompressor(level=19)
    return {"romfs/" + TITLE_ARCHIVE: c.compress(bytes(out))}


LISTS = "Event/EventSetting/EventSettingComponentList"
COMPONENT = "?Event/EventSetting/EventSettingComponent/%s/%s.engine__event__%s.bgyml"
# (each title list: its parent, its category, and the components set: kind -> (what it has now, None: its parent's; ours)).
# NonEventMemberSetting None: no pause or hide of the world. (7fb099d0 and e6583119 "changed nothing" because the event never
# ran at the 3D title: ChangeBanc's UnloadBanc ended it, Fable 1 Dec; kept as the user tested them.) EventPlayEnvSetting (Dm_Title_0005,
# every title movie's parent; from RecordMovieTimelineEvent: FullSetting, IsEffectEventMode, IsDisableAutoDim, IsAutoFade,
# IsDisablePreLoad and more): OnlyDisableWaitStableAroundOnRestore, the game's setting with the fewest flags (one), so the
# movie plays as an event with none of FullSetting's (the no-event test, 78753c97: the title waits on the event, so it stays)
TITLE_LISTS = {
    "Dm_Title": ("FlowchartEvent", "FlowchartEvent", {"NonEventMemberSetting": ("AllPause", "None")}),
    "Dm_Title_0005": ("RecordMovieTimelineEvent", "TimelineEvent", {"NonEventMemberSetting": (None, "None"),
                                                                     "EventPlayEnvSetting": (None, "OnlyDisableWaitStableAroundOnRestore")}),
}


def component(kind, name):
    return COMPONENT % (kind, name, kind)


def title_events(romfs):
    """The title's event setting lists with the components above (path -> bytes)"""
    files = {}
    for name, (parent, category, sets) in TITLE_LISTS.items():
        rel = "%s/%s.engine__event__EventSettingComponentList.bgyml" % (LISTS, name)
        data = open(os.path.join(romfs, rel), "rb").read()
        t = byml.read(data)
        expect(byml.write(t) == data, "%s is not read and written back unchanged" % name)
        expect(t.get("$parent") == "Work/%s/%s.engine__event__EventSettingComponentList.gyml" % (LISTS, parent) and
               t.get("Category") == category, "%s's parent or category" % name)
        comps = t.get("Components")
        expect(isinstance(comps, dict), "%s has no Components" % name)
        for kind, (now, ours) in sets.items():
            expect(os.path.isfile(os.path.join(romfs, component(kind, ours)[1:])), "no %s %s" % (kind, ours))
            expect(comps.get(kind) == (component(kind, now) if now else None), "%s's %s" % (name, kind))
            comps[kind] = component(kind, ours)
        files["romfs/" + rel] = byml.write(t)
    return files


MUSIC = "Sound/VrTitleMusic.txt"
SCENERY = "Sound/Scenery/"


def _pack_files(arc):
    """a SARC archive's files, name -> bytes"""
    expect(arc[:4] == b"SARC", "Pack/Bootup is not a SARC archive")
    hl = struct.unpack_from("<H", arc, 4)[0]
    data_off = struct.unpack_from("<I", arc, 0xc)[0]
    n = struct.unpack_from("<H", arc, hl + 6)[0]
    fnt = hl + 12 + 16 * n + 8
    out = {}
    for i in range(n):
        _, attr, s, e = struct.unpack_from("<IIII", arc, hl + 12 + 16 * i)
        out[arc[fnt + (attr & 0xFFFF) * 4:].split(b"\0")[0].decode()] = arc[data_off + s:data_off + e]
    return out


def title_music(romfs):
    """Each map's own sound, as the game gives it (the hub on d04215ea, 1 Dec: Goron City's music at Death Mountain Trail from a
    region table of guesses). A map's GameBancParam names its Scenery (SoundSceneryName, a label; an adult map's from its $parent,
    the child's); the Scenery (Sound/Scenery/*.game__sound__SceneryParam in Pack/Bootup) has the BGM the game plays there (BgmName)
    and its ambience (BaseAmbientSound), its own $parent's where it has none. One line a map, tab-separated: the map, the label,
    the Scenery, BgmName, BaseAmbientSound ("" none), for host/vr_title_theme.c. Made from the player's files at each build"""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools", "generate"))
    from game_files import GameFiles
    g = GameFiles(romfs)
    if not g.exists("Pack/Bootup.Nin_Ounce_NVN2.pack.zs") or not os.path.isdir(os.path.join(romfs, "Banc", "GameBancParam")):
        print("title 3D: the maps' Scenery not read: the title's music by its map's name", file=sys.stderr)
        return {}
    pack = _pack_files(g.read("Pack/Bootup.Nin_Ounce_NVN2.pack.zs"))
    scen = {}
    for name, data in pack.items():
        if name.startswith(SCENERY) and name.endswith(".bgyml"):
            scen[name[len(SCENERY):].split(".")[0]] = byml.read(data)

    def inherit(table, key, field, read):
        for _ in range(8):
            x = read(key)
            if x is None:
                return ""
            if x.get(field) is not None:
                return x.get(field)
            parent = x.get("$parent", "")
            if not parent:
                return ""
            key = parent.split("/")[-1].split(".")[0]
        return ""

    labels = {x.get("Label"): n for n, x in scen.items() if isinstance(x.get("Label"), str)}
    folder = os.path.join(romfs, "Banc", "GameBancParam")
    bancs = {}

    def banc(m):
        if m not in bancs:
            rel = "Banc/GameBancParam/%s.game__banc__GameBancParam.bgyml" % m
            bancs[m] = byml.read(g.read(rel)) if g.exists(rel) else None
        return bancs[m]

    lines = []
    for f in sorted(os.listdir(folder)):
        if not f.endswith(".game__banc__GameBancParam.bgyml"):
            continue
        m = f.split(".")[0]
        label = inherit(bancs, m, "SoundSceneryName", banc)
        s = labels.get(label, "")
        bgm = inherit(scen, s, "BgmName", scen.get) if s else ""
        amb = inherit(scen, s, "BaseAmbientSound", scen.get) if s else ""
        lines.append("\t".join((m, label, s, bgm if isinstance(bgm, str) else "", amb if isinstance(amb, str) else "")))
    return {"romfs/" + MUSIC: ("\n".join(lines) + "\n").encode("utf-8")}


def module_ids(romfs):
    ids = set()
    folder = os.path.join(romfs, SEQUENCE)
    for name in os.listdir(folder):
        if name.endswith(".ainb"):
            d = open(os.path.join(folder, name), "rb").read()
            o = struct.unpack_from("<I", d, 0x70)[0]
            if 0 < o <= len(d) - 4:
                ids.add(struct.unpack_from("<I", d, o)[0])
    return ids


PRESETS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "camera", "view_host.c")


MAP_FIELD = 48   # (the map's name's field in each scene's string pool: the longest GameBancParam name is 33)


def presets(path=PRESETS):
    """The title's presets (vr/camera/view_host.c oot_vr_title_views: name, map, child, eye, at, hour, side), in order:
    (name, map, eye) each"""
    import re
    text = open(path, encoding="utf-8").read()
    table = text[text.index("oot_vr_title_views[] = {"):]
    table = table[:table.index("};")]
    num = r"(-?[0-9.]+)f"
    return [(m.group(1), m.group(2), (float(m.group(3)), float(m.group(4)), float(m.group(5))))
            for m in re.finditer(r'\{"([^"]+)", "([^"]+)", [01], \{%s, %s, %s\}' % (num, num, num), table)]


def preset_maps(path=PRESETS):
    """The maps the title's presets name, in order"""
    maps = []
    for _, m, _ in presets(path):
        if m not in maps:
            maps.append(m)
    return maps


def build(romfs, out_dir, scene):
    """The mod's files, path -> bytes; Differs when the player's files are not the ones this was written for. VrTitleScene is
    the scene's (Kokiri Forest's), streamed around its first preset's eye; each preset k has its own,
    VrTitleScene.p<k>.module.ainb: its map, streamed around its eye (host/mods.c serves the chosen preset's in its place).
    All are padded to
    one size (NULs after the string pool: empty strings), so the size table's entry for VrTitleScene, raised to the file the
    mod serves, holds whichever is served"""
    folder = os.path.join(romfs, SEQUENCE)
    template, ids = open(os.path.join(romfs, TEMPLATE), "rb").read(), module_ids(romfs)
    table = presets()
    home = next((eye for _, m, eye in table if m == scene), None)
    scenes = {"romfs/%s/%s.ainb" % (SEQUENCE, NAME): scene_module(template, scene, ids, home)}
    for k, (_, m, eye) in enumerate(table):
        scenes["romfs/%s/VrTitleScene.p%d.module.ainb" % (SEQUENCE, k)] = scene_module(template, m, ids, eye)
    size = (max(len(d) for d in scenes.values()) + 15) // 16 * 16
    files = {rel: d + bytes(size - len(d)) for rel, d in scenes.items()}
    variants = sorted(n for n in os.listdir(folder) if n.startswith("BeforeTitle.") and n.endswith(".module.ainb"))
    expect(variants, "no Sequence/BeforeTitle*.module.ainb")
    for n in variants:
        files["romfs/%s/%s" % (SEQUENCE, n)] = before_title(open(os.path.join(folder, n), "rb").read())
    files.update(title_events(romfs))
    files.update(title_layout(romfs))
    files.update(title_music(romfs))
    return files


def main(argv=None):
    a = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    a.add_argument("romfs")
    a.add_argument("mod")
    a.add_argument("--scene", default="KokiriForest_Child")
    a = a.parse_args(argv)
    try:
        files = build(a.romfs, a.mod, a.scene)
    except (Differs, KeyError, ValueError) as e:
        print("title 3D: not made: your game's files are not the ones it was written for (%s)" % e, file=sys.stderr)
        return 2
    for rel, data in files.items():
        path = os.path.join(a.mod, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path + ".new", "wb") as f:
            f.write(data)
        os.replace(path + ".new", path)
    # (this mod's own scenes an older build made and this one does not, e.g. 1 Dec's per-map VrTitleScene.b_<map> and the no-event
    # test's BeforeTitle*.noevent: removed)
    own = os.path.join(a.mod, "romfs", SEQUENCE)
    made = {os.path.basename(r) for r in files}
    for n in sorted(os.listdir(own)) if os.path.isdir(own) else []:
        if (n.startswith("VrTitleScene.") or n.endswith(".noevent.module.ainb")) and n.endswith(".module.ainb") and n not in made:
            os.remove(os.path.join(own, n))
    print("title 3D: %d files in %s (scene %s)" % (len(files), a.mod, a.scene))
    return 0


if __name__ == "__main__":
    sys.exit(main())
