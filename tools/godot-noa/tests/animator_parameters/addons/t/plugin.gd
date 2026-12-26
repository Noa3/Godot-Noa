@tool
extends EditorPlugin
func find_all(n: Node, cls: String, out: Array):
	if n.is_class(cls): out.append(n)
	for c in n.get_children(): find_all(c, cls, out)
func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ei := get_editor_interface()
	var root := Node.new(); root.name = "Root"
	var tree := AnimationTree.new(); tree.name = "Tree"; root.add_child(tree); tree.owner = root
	var sm := AnimationNodeStateMachine.new()
	var a := AnimationNodeAnimation.new(); var b := AnimationNodeAnimation.new()
	sm.add_node("A", a); sm.add_node("B", b)
	var tr := AnimationNodeStateMachineTransition.new(); tr.advance_condition = &"go"
	sm.add_transition("A", "B", tr)
	tree.tree_root = sm
	var ps := PackedScene.new(); ps.pack(root); ResourceSaver.save(ps, "res://t.tscn")
	root.free()
	ei.open_scene_from_path("res://t.tscn")
	await get_tree().create_timer(1.0).timeout
	tree = ei.get_edited_scene_root().get_node("Tree")
	ei.get_selection().clear()
	ei.get_selection().add_node(tree)
	await get_tree().process_frame
	await get_tree().process_frame
	var panels := []; find_all(ei.get_base_control(), "AnimatorParametersPanel", panels)
	print("panels: ", panels.size())
	var cbs := []; find_all(panels[0], "CheckBox", cbs)
	print("checkboxes: ", cbs.size())
	var labels := []; find_all(panels[0], "Label", labels)
	for l in labels: print("LABEL: ", l.text)
	var ok := panels.size() == 1 and cbs.size() >= 1
	if cbs.size() >= 1:
		cbs[0].button_pressed = true
		cbs[0].toggled.emit(true)
		await get_tree().process_frame
		print("go: ", tree.get("parameters/conditions/go"))
		ok = ok and tree.get("parameters/conditions/go") == true
	cbs[0].button_pressed = false
	cbs[0].toggled.emit(false)
	Animators.set_trigger(tree, "go")
	ok = ok and Animators.get_bool(tree, "go") == true
	for i in 4: await get_tree().process_frame
	print("trigger reset: ", Animators.get_bool(tree, "go") == false)
	ok = ok and Animators.get_bool(tree, "go") == false
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
