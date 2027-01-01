extends Node
# Autoload: used by name from main.gd.

signal helper_signal(text)

var counter := 0

func greet(who: String) -> String:
	counter += 1
	return "Hello from the helper, " + who

func secret_name() -> String:
	return "helper_secret_value"
