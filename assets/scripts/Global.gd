extends Node

enum GameType { SINGLEPLAYER, MULTIPLAYER }
var game_type: GameType

var zip_world_save: bool
var world_name: String
var world_seed: int
var server_socket: String
var render_distance: int = 32
var simulate_distance: int = 8
var sensitivity: float = 0.0043

const world_saves: String = "user://game/saves"
const server_list: String = "user://game/server_list.json"

var canvas: CanvasLayer = CanvasLayer.new()
var dimmer: ColorRect = ColorRect.new()
var cur_scene: Node

var scenes: Array[Node] = []
var popup_scenes: Array[Node] = []
	
func _clear_popup_scenes():
	if not popup_scenes: return
	cur_scene.queue_free()
	canvas.remove_child(dimmer)
	
	for e in popup_scenes: e.queue_free()
	popup_scenes.clear()
	
func _detach_cur() -> void:
	if cur_scene: canvas.remove_child(cur_scene)
	
func _save_cur(stack: Array[Node]) -> void:
	stack.push_back(cur_scene)

func _attach_cur(scene: Node) -> void:
	cur_scene = scene
	canvas.add_child(scene)

func _ready() -> void:
	get_tree().current_scene.queue_free()
	
	add_child(canvas)
	_attach_cur(preload("res://scenes/menu.tscn").instantiate())
	
	dimmer.color = Color(0.0, 0.0, 0.0, 0.55)
	dimmer.mouse_filter = Control.MOUSE_FILTER_STOP
	dimmer.set_anchors_preset(Control.PRESET_FULL_RECT)
	
func current_scene() -> Node:
	if popup_scenes: return popup_scenes[0]
	return cur_scene
	
func current_popup_scene() -> Node:
	if popup_scenes: return cur_scene
	return null

func popup(packed_scene: PackedScene) -> void:
	if popup_scenes: _detach_cur()
	else: canvas.add_child(dimmer)
	
	_save_cur(popup_scenes)
	_attach_cur(packed_scene.instantiate())

func go_to(packed_scene: PackedScene):
	_clear_popup_scenes()
	_save_cur(scenes)
	_detach_cur()
	_attach_cur(packed_scene.instantiate())
	
func teleport_to(packed_scene: PackedScene):
	_clear_popup_scenes()
	_detach_cur()
	_attach_cur(packed_scene.instantiate())

func ret_last_scene():
	if popup_scenes:
		var last_scene = popup_scenes.pop_back()
		cur_scene.queue_free()
		
		if popup_scenes:
			_attach_cur(last_scene)
		else:
			canvas.remove_child(dimmer)
			cur_scene = last_scene
		
		return
		
	if not scenes: return
	
	cur_scene.queue_free()
	_attach_cur(scenes.pop_back())
	
func back_to_first_scene():
	cur_scene.queue_free()
	
	_clear_popup_scenes()
	_attach_cur(scenes.pop_front())
	
	for e in scenes: e.queue_free()
	scenes.clear()
