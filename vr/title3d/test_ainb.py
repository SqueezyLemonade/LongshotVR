"""The AINB writer and the 3D title's patch, tested on YOUR game files (nothing of them is in the repository):

    python test_ainb.py [<romfs>]        (or LONGSHOT_ROMFS=<romfs>; with neither: only the game-free part, then "skipped")

- murmur3: known vectors (no game files).
- Every Sequence/*.ainb read and written unchanged is byte for byte the file (BeforeTitle, its .110 variant and OpenTitle
  named), with how much of each file the model writes from what it read; every node's stored name hash is murmur3 of its name.
- The title mod built from those files: each patched file read again gives what the patch meant, and is itself written back
  byte for byte. Exit 0: passed or skipped; 1: failed.
vr/tools/test.py runs the same as its title3d check (--romfs).
"""
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ainb  # noqa: E402
import build_title3d  # noqa: E402


class Skipped(Exception):
    pass


def check_hash():
    vectors = {b"": 0, b"a": 0x3C2569B2, b"hello": 0x248BFA47, b"The quick brown fox jumps over the lazy dog": 0x2E4FF723}
    for data, want in vectors.items():
        got = ainb.murmur3(data)
        assert got == want, "murmur3(%r) = %#x, not %#x" % (data, got, want)


def check_round_trip(romfs):
    folder = os.path.join(romfs, "Sequence")
    names = sorted(n for n in os.listdir(folder) if n.endswith(".ainb"))
    for must in ("BeforeTitle.module.ainb", "BeforeTitle.110.module.ainb", "OpenTitle.module.ainb", "ChangeBancOnMain.module.ainb"):
        assert must in names, "no Sequence/%s" % must
    covered = []
    for n in names:
        data = open(os.path.join(folder, n), "rb").read()
        f = ainb.Ainb(data)
        out = f.write(covered)
        assert out == data, "%s: written back, it differs (%d against %d bytes)" % (n, len(out), len(data))
        for i, node in enumerate(f.nodes):
            if node.name:
                assert node.n.name_hash == ainb.murmur3(node.name.encode()), "%s #%d: its name hash is not murmur3" % (n, i)
    return len(names), min(covered), sum(covered) / len(covered)


def check_mod(romfs):
    files = build_title3d.build(romfs, None, "KokiriForest_Child")
    with tempfile.TemporaryDirectory(prefix="title3d-") as d:   # (written and read back as the game would find them)
        for rel, data in files.items():
            os.makedirs(os.path.join(d, os.path.dirname(rel)), exist_ok=True)
            open(os.path.join(d, rel), "wb").write(data)
        for rel in files:
            data = open(os.path.join(d, rel), "rb").read()
            if rel.endswith(".ainb"):
                assert ainb.Ainb(data).write() == data, "%s: not written back byte for byte" % rel
    scene = ainb.Ainb(files["romfs/Sequence/VrTitleScene.module.ainb"])
    assert scene.file_name == "VrTitleScene.module"
    assert [n.name for n in scene.nodes][5] == "SeqOneShotSetValidAutoSave"
    assert [x.name for x in scene.inputs(5, "bool")] == ["IsValid"] and scene.inputs(5, "bool")[0].imm is False
    for k, v in build_title3d.CHANGE_BANC.items():
        assert scene.input(1, "bool", k).imm is (True if k == "IsOverrideTraverseBasePos" else v), k
    table = build_title3d.presets()
    home = next(eye for _, m, eye in table if m == "KokiriForest_Child")
    assert all(abs(a - b) < 1e-4 for a, b in zip(scene.input(1, "vec3", "OverrideTraversePos").imm, home)), "the home scene's centre"
    # (one scene a preset: its map, streamed around its eye, all one size)
    per = ["romfs/Sequence/VrTitleScene.p%d.module.ainb" % k for k in range(len(table))]
    assert all(r in files for r in per) and len({len(files[r]) for r in per} | {len(files["romfs/Sequence/VrTitleScene.module.ainb"])}) == 1
    # (no per-map scenes: Last save is a preset of the save's area, vr/camera/view_host.c)
    assert not [r for r in files if "/VrTitleScene.b_" in r]
    # (the variants alike byte for byte but for OverrideTraversePos and the map's fixed name field: the host merges another map's
    # into the kept scene's memory, vr/camera/view_host.c; a variant whose offsets moved froze the title, 1 Dec)
    for a, b in zip(per, per[1:]):
        diff = [i for i in range(len(files[a])) if files[a][i] != files[b][i]]
        starts = [i for k, i in enumerate(diff) if not k or i - diff[k - 1] > 16]   # (as the host counts them: within 16 bytes, one)
        ends = [diff[k - 1] for k, i in enumerate(diff) if k and i - diff[k - 1] > 16] + ([diff[-1]] if diff else [])
        assert len(starts) <= 3 and all(e - s + 1 <= 64 for s, e in zip(starts, ends)), (a, b, list(zip(starts, ends)))
    for r, (_, m, eye) in zip(per, table):
        f = ainb.Ainb(files[r])
        assert f.input(2, "string", "Input1").imm == m and f.input(1, "bool", "IsOverrideTraverseBasePos").imm is True, r
        assert all(abs(a - b) < 1e-4 for a, b in zip(f.input(1, "vec3", "OverrideTraversePos").imm, eye)), r
    assert scene.input(2, "string", "Input1").imm == "KokiriForest_Child"
    assert scene.nodes[7].name == "OpenTitle.module"
    assert [scene.strings.at(m.path_off) for m in scene.modules] == ["ChangeBanc.module.ainb", "OpenTitle.module.ainb",
                                                                    "CloseLoadingFade.module.ainb"]
    assert scene.nodes[3].name == "CloseLoadingFade.module" and scene.nodes[3].n.flags == scene.nodes[7].n.flags
    assert [(x.name, x.imm) for x in scene.inputs(3, "bool")] == [("IsSkipMainLayerVisible", False)]
    assert not any(scene.inputs(3, t) for t in ainb.TYPES if t != "bool") and not any(scene.prop_entries(3, t) for t in ainb.TYPES)
    assert [(x.name, x.imm) for x in scene.inputs(5, "bool")] == [("IsValid", False)]   # (#5 untouched by #3's entry)
    # (the order: #4 = autosave off (#5), then #6 = ChangeBanc (#1), CloseLoadingFade (#3), OpenTitle (#7))
    assert scene.commands[0].main == 4
    ids = build_title3d.module_ids(romfs)
    import struct
    assert struct.unpack_from("<I", files["romfs/Sequence/VrTitleScene.module.ainb"], scene.header[28])[0] not in ids
    variants = [r for r in files if "/BeforeTitle." in r]
    assert "romfs/Sequence/BeforeTitle.110.module.ainb" in variants, variants
    for rel in variants:
        f = ainb.Ainb(files[rel])
        names = [n.name for n in f.nodes]
        assert "OpenTitle.module" not in names and names.count("VrTitleScene.module") == 1, rel
        assert f.module_entry("VrTitleScene.module.ainb")
        original = ainb.Ainb(open(os.path.join(romfs, rel[len("romfs/"):]), "rb").read())
        assert len(original.nodes) == len(f.nodes)
        assert sum(a.name != b.name for a, b in zip(original.nodes, f.nodes)) == 1, rel   # (only the call)
    # (the title's event lists: the components set, everything else as the game's)
    for name, (_, _, sets) in build_title3d.TITLE_LISTS.items():
        rel = "romfs/%s/%s.engine__event__EventSettingComponentList.bgyml" % (build_title3d.LISTS, name)
        got = build_title3d.byml.read(files[rel])
        was = build_title3d.byml.read(open(os.path.join(romfs, rel[len("romfs/"):]), "rb").read())
        for kind, (_, ours) in sets.items():
            assert got["Components"].pop(kind) == build_title3d.component(kind, ours), (name, kind)
            was["Components"].pop(kind, None)
        assert repr(got) == repr(was), name
        assert build_title3d.byml.write(build_title3d.byml.read(files[rel])) == files[rel], name
    # (another map's scene: the same size as the scene's, its own map in BancParam's concatenation. Since e3c2cea42 these are the
    # presets' own VrTitleScene.p<k>, checked above; build() has no maps= any more. Here: at least one is on another map)
    others = [(r, m) for r, (_, m, _) in zip(per, table) if m != "KokiriForest_Child"]
    assert others, "no preset on another map than the home scene"
    for r, m in others:
        other = files[r]
        assert len(other) == len(files["romfs/Sequence/VrTitleScene.module.ainb"]), r
        assert ainb.Ainb(other).input(2, "string", "Input1").imm == m and ainb.Ainb(other).write() == other, r
    return sorted(files)


def run(romfs):
    check_hash()
    if not romfs or not os.path.isdir(os.path.join(romfs, "Sequence")):
        raise Skipped("no game files (a romfs folder with Sequence/): the round trip and the mod need them")
    n, low, mean = check_round_trip(romfs)
    files = check_mod(romfs)
    return "%d sequence files written back byte for byte (the model writes %.0f%% of each on average, %.0f%% at least); " \
           "the mod's %d files as meant" % (n, 100 * mean, 100 * low, len(files))


if __name__ == "__main__":
    try:
        print("passed:", run(sys.argv[1] if len(sys.argv) > 1 else os.environ.get("LONGSHOT_ROMFS")))
    except Skipped as e:
        print("skipped:", e)
    except AssertionError as e:
        print("FAILED:", e)
        sys.exit(1)
