@tool
class_name PuppeteerOcclusionTools
extends RefCounted
## Edits for hiding a layer where other layers cover it ("occluded_by", see FORMAT.md) and for layers that only act as masks or
## occluders. Static, on a document dictionary; [PuppeteerDocument] wraps them in undoable steps.
##
## Editor code: it is not part of an exported game.


## The layers that can occlude [param id]: every other mesh that is not itself masked or occluded by id (Iki, which this figure can
## be saved as, does not allow chains of occlusion).
static func candidates(doc: Dictionary, id: String) -> Array:
	var out := []
	for n: Dictionary in doc.get("nodes", []):
		if n["type"] == "mesh" and n["id"] != id and (n.get("masks", []) as Array).is_empty() and (n.get("occluded_by", []) as Array).is_empty():
			out.append(n["id"])
	return out


## Makes [param id] hidden where [param occluders] cover it, by [param amount] (0 to 1). An empty list clears it. False (nothing
## changed) if [param id] is not a mesh, is masked, an occluder is not a mesh or is the layer itself.
static func set_occluders(doc: Dictionary, id: String, occluders: Array, amount: float) -> bool:
	var node := _find(doc, id)
	if node.is_empty() or node["type"] != "mesh":
		return false
	if occluders.is_empty():
		var had := node.has("occluded_by") or node.has("occlusion")
		node.erase("occluded_by")
		node.erase("occlusion")
		return had
	if not (node.get("masks", []) as Array).is_empty():
		return false
	var list := []
	for oid: Variant in occluders:
		var o := _find(doc, String(oid))
		if o.is_empty() or o["type"] != "mesh" or o["id"] == id or list.has(o["id"]):
			return false
		list.append(o["id"])
	node["occluded_by"] = list
	var a := clampf(amount, 0.0, 1.0)
	if is_equal_approx(a, 1.0):
		node.erase("occlusion")
	else:
		node["occlusion"] = a
	return true


## A layer that is not drawn itself but still masks or occludes others (the same flag "hidden" sets, without the check box).
static func set_mask_only(doc: Dictionary, id: String, mask_only: bool) -> bool:
	var node := _find(doc, id)
	if node.is_empty() or node["type"] != "mesh":
		return false
	if bool(node.get("mask_only", false)) == mask_only:
		return false
	if mask_only:
		node["mask_only"] = true
	else:
		node.erase("mask_only")
	return true


## The occluders of a layer and the amount, for the dialog: {by: Array, amount: float}.
static func state_of(doc: Dictionary, id: String) -> Dictionary:
	var node := _find(doc, id)
	return {"by": (node.get("occluded_by", []) as Array).duplicate(), "amount": float(node.get("occlusion", 1.0))}


static func _find(doc: Dictionary, id: String) -> Dictionary:
	for n: Dictionary in doc.get("nodes", []):
		if n["id"] == id:
			return n
	return {}
