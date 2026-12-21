extends HSlider

func _ready() -> void:
	value_changed.connect(_on_slider_changed)
	set_value(Global.simulate_distance)

func _on_slider_changed(slider_value: float) -> void:
	$Name.text = "Simulate distance: " + str(int(slider_value))
	Global.simulate_distance = int(slider_value)
