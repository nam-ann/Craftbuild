extends TextEdit

func _ready() -> void:
	text_changed.connect(_on_text_changed)
	text = Global.player_name

func _on_text_changed() -> void:
	Global.player_name = text
