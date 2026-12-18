extends Button

func _ready() -> void:
	button_up.connect(_on_release)

func _on_release():
	Global.back_to_first_scene()
