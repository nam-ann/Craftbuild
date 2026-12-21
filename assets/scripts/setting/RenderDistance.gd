extends HSlider

func _ready() -> void:
	value_changed.connect(_on_slider_changed)
	set_value(Global.render_distance)

func _on_slider_changed(slider_value: float) -> void:
	$Name.text = "Render distance: " + str(int(slider_value))
	Global.render_distance = int(slider_value)
