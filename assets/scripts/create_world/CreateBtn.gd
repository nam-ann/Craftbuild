extends Button

func _ready() -> void:
	button_up.connect(_on_release)
	var dir = DirAccess.open(Global.world_saves)
	if not dir: return
		
	dir.list_dir_begin()
	var folder_name = dir.get_next()
	var i = 1

	while folder_name != "":
		if (folder_name.contains("My World")): i += 1
		folder_name = dir.get_next()
	dir.list_dir_end()
	
	if (i > 1): $"../WorldName".text = "My World " + str(i)

func _on_release():
	var world_name = $"../WorldName".text.strip_edges()
	
	if not check_name(world_name): return
	
	Global.world_name = world_name
	Global.world_seed = int($"../Seed".text)
	Global.go_to(preload("res://scenes/game.tscn"))
	
func check_name(world_name: String) -> bool:
	if not world_name: return false
	
	var targets = ["\\", "/", ":", "*", "?", "\"", "<", ">", "|"]

	for t in targets:
		if world_name.contains(t):
			return false
	
	var path = Global.world_saves.path_join(world_name)
	return not DirAccess.dir_exists_absolute(ProjectSettings.globalize_path(path))
