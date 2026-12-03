extends Button

func _ready() -> void:
	button_up.connect(_on_release)

func _on_release():
	Global.go_to(preload("res://scenes/server_list.tscn"))
