extends RefCounted
## Tiny two-language string table (English / German).

static var lang := "en"

const T := {
	"en": {
		"title": "DUSTWYRM",
		"tagline": "Ride the giants of the desert.",
		"play": "RIDE",
		"again": "RIDE AGAIN",
		"menu": "MENU",
		"name": "Your name",
		"goal": "Eat glimmers to grow. Make other worms run into your body. Never run into someone else's.",
		"how_title": "HOW TO PLAY",
		"c_steer": "Mouse or A / D  -  steer",
		"c_surge": "Hold left mouse or Shift  -  SURGE (uses energy)",
		"c_dive": "Space or right mouse  -  DIVE under the sand",
		"c_drift": "Hold Q  -  DRIFT (sharper turns)",
		"t_steer": "Drag on the left side  -  steer",
		"t_buttons": "Buttons on the right  -  SURGE, DIVE, DRIFT",
		"quality": "Graphics",
		"q_auto": "Auto",
		"q_high": "High",
		"q_low": "Low",
		"sound": "Sound",
		"on": "On",
		"off": "Off",
		"length": "Length",
		"score": "Score",
		"worms": "WORMS",
		"surge": "SURGE",
		"dive": "DIVE",
		"drift": "DRIFT",
		"you": "You",
		"cut_off": "%s cut off %s",
		"you_cut": "You cut off %s!",
		"cut_you": "%s cut you off",
		"storm": "%s was lost in the storm",
		"storm_you": "You were lost in the storm",
		"storm_warn": "STORM AHEAD - TURN BACK",
		"dead_by": "You were cut off by %s",
		"dead_storm": "Lost in the storm",
		"stats": "Length %d m   -   Score %d   -   Rank %d of %d",
		"best": "Best score: %d",
		"loading": "Shaping the dunes...",
		"fan": "A demo made with GodotN",
		"rotate": "Tip: landscape works best on phones.",
		"hint_first": "Eat the golden glimmers!",
	},
	"de": {
		"title": "DUSTWYRM",
		"tagline": "Reite die Giganten der Wüste.",
		"play": "LOSREITEN",
		"again": "NOCHMAL",
		"menu": "MENÜ",
		"name": "Dein Name",
		"goal": "Sammle Glimmer, um zu wachsen. Bring andere Würmer dazu, in deinen Körper zu fahren. Fahr nie in einen fremden.",
		"how_title": "SO SPIELT MAN",
		"c_steer": "Maus oder A / D  -  lenken",
		"c_surge": "Linke Maustaste oder Shift halten  -  SPURT (kostet Energie)",
		"c_dive": "Leertaste oder rechte Maustaste  -  UNTERTAUCHEN",
		"c_drift": "Q halten  -  DRIFT (engere Kurven)",
		"t_steer": "Links ziehen  -  lenken",
		"t_buttons": "Tasten rechts  -  SPURT, TAUCHEN, DRIFT",
		"quality": "Grafik",
		"q_auto": "Auto",
		"q_high": "Hoch",
		"q_low": "Niedrig",
		"sound": "Ton",
		"on": "An",
		"off": "Aus",
		"length": "Länge",
		"score": "Punkte",
		"worms": "WÜRMER",
		"surge": "SPURT",
		"dive": "TAUCHEN",
		"drift": "DRIFT",
		"you": "Du",
		"cut_off": "%s schneidet %s ab",
		"you_cut": "Du schneidest %s ab!",
		"cut_you": "%s schneidet dich ab",
		"storm": "%s ging im Sturm verloren",
		"storm_you": "Du bist im Sturm verloren gegangen",
		"storm_warn": "STURM VORAUS - UMKEHREN",
		"dead_by": "Du wurdest von %s abgeschnitten",
		"dead_storm": "Im Sturm verloren",
		"stats": "Länge %d m   -   Punkte %d   -   Platz %d von %d",
		"best": "Bestwert: %d",
		"loading": "Die Dünen entstehen...",
		"fan": "Eine Demo, gemacht mit GodotN",
		"rotate": "Tipp: Auf dem Handy geht Querformat am besten.",
		"hint_first": "Friss die goldenen Glimmer!",
	},
}


static func L(key: String) -> String:
	var d: Dictionary = T.get(lang, T["en"])
	if d.has(key):
		return d[key]
	return T["en"].get(key, key)


static func detect() -> void:
	var l := OS.get_locale_language()
	lang = "de" if l.begins_with("de") else "en"
