extends Node

enum GameType { SINGLEPLAYER, MULTIPLAYER }
var game_type: GameType

var world_name: String
var world_seed: int
var server_socket: String
var render_distance: int = 32
var sensitivity: float = 0.0043

const world_saves: String = "user://game/saves"
const server_list: String = "user://game/server_list.json"

var stack_scene: Array[String] = []

var popup_scene: CanvasLayer = null
var stack_popup_scene: Array[Node] = []

func popup(scene: PackedScene) -> void:
	if not popup_scene:
		var dimmer = ColorRect.new()
		dimmer.color = Color(0.0, 0.0, 0.0, 0.55)
		dimmer.mouse_filter = Control.MOUSE_FILTER_STOP
		dimmer.set_anchors_preset(Control.PRESET_FULL_RECT)
		
		popup_scene = CanvasLayer.new()
		popup_scene.add_child(dimmer)
		add_child(popup_scene)
	else:
		var last_scene = popup_scene.get_children()[-1]
		popup_scene.remove_child(last_scene)
		stack_popup_scene.push_back(last_scene)
	
	popup_scene.add_child(scene.instantiate())

func _clear_popup_scene():
	if popup_scene:
		for scene in stack_popup_scene: scene.queue_free()
		popup_scene.queue_free()
		popup_scene = null

func go_to(path: String):
	_clear_popup_scene()
	stack_scene.push_back(get_tree().current_scene.scene_file_path)
	get_tree().change_scene_to_file(path)
	
func teleport_to(path: String):
	_clear_popup_scene()
	get_tree().change_scene_to_file(path)

func ret_last_scene():
	if popup_scene:
		if stack_popup_scene.is_empty():
			popup_scene.queue_free()
			popup_scene = null
		else:
			popup_scene.get_children().pop_back().queue_free()
			popup_scene.add_child(stack_popup_scene.pop_back())
		return
	
	if stack_scene.is_empty(): return
	get_tree().change_scene_to_file(stack_scene.pop_back())
