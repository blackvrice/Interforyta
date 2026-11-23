"""Exercise Designer edits and native preview replacement on the same Editor Shell."""
import argparse
import copy
from dataclasses import replace
import json
from pathlib import Path
import tempfile
from time import perf_counter_ns

from compare_complexity_diagnostics import capture, read, require, sha, write
from controlled_change import equal
from phase3_designer import Edit, EditorDocument, from_typed_export, from_xml, to_typed_input, to_xml
from phase3_markup import lower
from run_phase3_markup import FIXTURE as MARKUP_FIXTURE, SOURCES, editor_reference, replace_once


ROOT = Path(__file__).resolve().parents[1]
FIXTURE = ROOT / "fixtures/phase3-designer.json"


def write_source(directory, name, contents):
    path = directory / name
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        stream.write(contents)
    return path


def check_rejections(model, edit, move):
    state = model.nodes, model.revision, tuple(model.undo_stack), tuple(model.redo_stack)
    attempts = [
        (0, (edit,), "Revision conflict"),
        (1, (replace(edit, before="Old text"),), "Previous value conflict"),
        (1, (replace(edit, before=edit.after, after="Temporary"), replace(move, before=move.after, after=(0, 0, 0, 1))),
         "Bounds outside"),
        (1, (replace(edit, before=edit.after), replace(edit, before=edit.after)), "Duplicate edit target"),
        (1, (Edit(edit.id, "id", edit.id, "changed.id"),), "outside the editable"),
    ]
    messages = []
    for revision, edits, expected in attempts:
        try:
            model.apply(revision, edits)
        except ValueError as error:
            require(expected in str(error), f"Unexpected edit rejection: {error}")
            messages.append(str(error))
        else:
            raise ValueError(f"Expected edit rejection: {expected}")
        equal((model.nodes, model.revision, tuple(model.undo_stack), tuple(model.redo_stack)), state,
              "Rejected edit changed the document or history")
    return messages


def editor_frames(edit, move):
    editor = read(MARKUP_FIXTURE)["editor"]
    surface = read(ROOT / "fixtures/tokens.json")["dark"]
    initial, selected = editor_reference(editor, surface["text"], surface)
    edited = copy.deepcopy(selected)
    text = edit.after + editor["selected_after"]
    for node in edited["nodes"]:
        if node["id"] == edit.id:
            node["text"] = text
        if node["id"] == move.id:
            node["bounds"] = list(move.after)
    for paint in edited["paint"]:
        if paint["node"] == edit.id and paint["op"] == "text":
            paint["text"] = text
        if paint["node"] == move.id:
            paint["bounds"] = list(move.after)
    return initial, selected, edited


def check_frames(frames, edit, move):
    initial, selected, edited = editor_frames(edit, move)
    steps = [
        ("initial", initial), ("select_camera", selected), ("xml_edit", edited), ("retained_input", edited),
        ("typed_undo", selected), ("xml_redo", edited), ("typed_roundtrip", edited),
    ]
    expected = [dict(frame, sequence=index, event=event) for index, (event, frame) in enumerate(steps)]
    equal(frames, expected, "Designer preview frames differ from the independent Editor reference")
    return expected[2]


def registered_edits():
    fixture = read(FIXTURE)
    require(fixture["protocol"] == "p3-designer-roundtrip-v1", "Unknown Designer protocol")
    text_edit, bounds_edit = fixture["edits"]
    edit = Edit(**text_edit)
    move = Edit(bounds_edit["id"], "bounds", tuple(bounds_edit["before"]), tuple(bounds_edit["after"]))
    return fixture["protocol"], edit, move


def run(executable, output):
    protocol, edit, move = registered_edits()
    output.mkdir(parents=True, exist_ok=False)

    export = capture(output, "typed-export", [executable, "--export"], ROOT, None, timeout=15)
    require(export["exit_code"] == 0 and not export["stderr"], f"C++ Editor export failed: {export['stderr']}")
    source = (SOURCES / "editor.xml").read_text(encoding="utf-8")
    begin = perf_counter_ns()
    authored = from_typed_export(export["stdout"].replace("\r\n", "\n"))
    base = from_xml("editor.xml", source)
    equal(authored, base, "Authored C++ and XML Editor semantics differ")
    equal(from_xml("export.xml", to_xml(authored)), authored, "C++ to XML changed Editor semantics")
    import_export_ns = perf_counter_ns() - begin

    model = EditorDocument(authored)
    model.apply(0, (edit, move))
    edited, edited_revision = model.nodes, model.revision
    model_rejections = check_rejections(model, edit, move)
    model.undo()
    undone, undo_revision = model.nodes, model.revision
    model.redo()
    equal((model.nodes, model.revision), (edited, 3), "Redo did not restore the edit at a new revision")
    equal((undone, undo_revision), (base, 2), "Undo did not restore the original at a new revision")

    begin = perf_counter_ns()
    edited_xml = to_xml(edited)
    redo_xml = to_xml(model.nodes)
    authored_again = from_xml("edited.xml", edited_xml)
    equal(authored_again, edited, "Edited XML reimport changed Editor semantics")
    equal(redo_xml, edited_xml, "Redo XML differs from the committed edit")
    edited_typed = to_typed_input(authored_again)
    undo_typed = to_typed_input(undone)
    edit_roundtrip_ns = perf_counter_ns() - begin

    invalid_name = replace_once(edited_xml, " + selected", " + missing_selected")
    invalid_layout = replace_once(edited_xml, f"fixed{move.after}", "fixed(228, 24, width + 1048576, 488)")
    markup = {
        "edited": edited_xml, "invalid-name": invalid_name, "invalid-layout": invalid_layout, "redo": redo_xml,
    }
    paths, origin_maps, lowering_ns = {}, {}, {}
    for name, xml_source in markup.items():
        write_source(output, f"{name}.xml", xml_source)
        begin = perf_counter_ns()
        lowered, origin_maps[name] = lower(f"{name}.xml", xml_source)
        lowering_ns[name] = perf_counter_ns() - begin
        paths[name] = write_source(output, f"{name}.gui", lowered)
    undo = write_source(output, "undo.tsv", undo_typed)
    typed = write_source(output, "edited.tsv", edited_typed)
    command = [executable, paths["edited"], paths["invalid-name"], paths["invalid-layout"], undo, paths["redo"], typed]
    preview = capture(output, "native-preview", command, ROOT, None, timeout=15)
    require(preview["exit_code"] == 0 and not preview["stderr"], f"Native preview failed: {preview['stderr']}")
    recording = json.loads(preview["stdout"])
    retained = check_frames(recording["frames"], edit, move)
    equal(recording["retired_handles_rejected"], 4, "Replaced previews retained input handles")
    expected_rejections = [("invalid-name", "E_NAME", edit.id), ("invalid-layout", "E_LAYOUT", move.id)]
    diagnostics = []
    for rejection, (name, code, node_id) in zip(recording["rejections"], expected_rejections, strict=True):
        equal(rejection["retained"], retained, "Rejected code changed the last committed preview")
        line = rejection["line"]
        require(rejection["code"] == code and 1 <= line <= len(origin_maps[name]), "Unexpected preview diagnostic")
        origin = origin_maps[name][line - 1]
        xml_line = int(origin.rsplit(":", 1)[1])
        require(f'id="{node_id}"' in markup[name].splitlines()[xml_line - 1], "Diagnostic maps to the wrong Editor node")
        diagnostics.append(dict(code=code, source=origin, node_id=node_id))

    write(output / "summary.json", dict(
        protocol=protocol, fixture_sha256=sha(FIXTURE.read_bytes()),
        authored_xml_sha256=sha((SOURCES / "editor.xml").read_bytes()), stable_ids=[node.id for node in base],
        revisions=[0, edited_revision, undo_revision, model.revision], frames_verified=len(recording["frames"]),
        rejected_edits=model_rejections, rejected_previews=diagnostics,
        retired_handles_rejected=recording["retired_handles_rejected"], retained_input_accepted=True,
        measurements=dict(import_export_ns=import_export_ns, edit_roundtrip_ns=edit_roundtrip_ns,
                          lowering_ns=lowering_ns, native_process_wall_ms=preview["wall_ms"],
                          incremental_build_ms=None, integrated_preview_p95_ms=None),
        artifacts_sha256={path.name: sha(path.read_bytes()) for path in sorted(output.iterdir())},
    ))
    print(f"{protocol}: {len(recording['frames'])} frames, {len(model_rejections)} rejected edits, "
          f"{len(diagnostics)} rejected previews, {recording['retired_handles_rejected']} retired handles")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--executable", required=True, type=Path)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument("--output", type=Path)
    mode.add_argument("--check", action="store_true")
    args = parser.parse_args()
    if args.check:
        with tempfile.TemporaryDirectory(prefix="gui-phase3-designer-") as directory:
            run(args.executable.resolve(), Path(directory) / "result")
    else:
        run(args.executable.resolve(), args.output.resolve())


if __name__ == "__main__":
    main()
