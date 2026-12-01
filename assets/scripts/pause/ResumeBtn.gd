extends Button

@onready var world: Main = get_tree().current_scene

func _ready() -> void:
	button_up.connect(_on_release)

func _on_release():
	world.resume()
