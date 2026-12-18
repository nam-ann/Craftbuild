extends HSlider

func _ready() -> void:
	value = Global.simulate_distance
	value_changed.connect(_on_slider_changed)

func _on_slider_changed(slider_value) -> void:
	$Name.text = "Simulate distance: " + str(int(slider_value))
	Global.simulate_distance = int(slider_value)
