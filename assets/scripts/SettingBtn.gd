extends Button

const scene: PackedScene = preload("res://scenes/setting.tscn")

func _ready() -> void:
	pressed.connect(_on_release)

func _on_release():
	Global.popup(scene)
