"""The invented old man: fixed, seeded-looking mix of CC0 MakeHuman morph targets.
Nothing here traces back to a real person. Weights are hand-chosen to give an aged, slightly asymmetric,
heavy-lidded face with a nose that has a bump and a soft jaw line."""

MACRO = [
    ("macrodetails/caucasian-male-old", 1.0),
    ("macrodetails/universal-male-old-averagemuscle-averageweight", 1.0),
]

FACE = [
    ("head/head-age-incr", 1.0),
    ("head/head-rectangular", 0.1),
    ("head/head-scale-depth-incr", 0.15),
    ("head/head-scale-vert-decr", 0.5),
    ("head/head-scale-horiz-incr", 0.3),
    ("forehead/forehead-nubian-incr", 0.1),
    ("forehead/forehead-temple-decr", 0.45),
    ("eyebrows/eyebrows-trans-down", 0.25),
    ("eyebrows/eyebrows-angle-down", 0.2),
    ("cheek/l-cheek-volume-decr", 0.7), ("cheek/r-cheek-volume-decr", 0.6),
    ("cheek/l-cheek-bones-incr", 0.4), ("cheek/r-cheek-bones-incr", 0.45),
    ("cheek/l-cheek-trans-down", 0.5), ("cheek/r-cheek-trans-down", 0.4),
    ("eyes/l-eye-bag-incr", 0.9), ("eyes/r-eye-bag-incr", 0.8),
    ("eyes/l-eye-bag-height-incr", 0.3), ("eyes/r-eye-bag-height-incr", 0.4),
    ("eyes/l-eye-eyefold-down", 0.12), ("eyes/r-eye-eyefold-down", 0.1),
    ("eyes/l-eye-corner2-down", 0.3), ("eyes/r-eye-corner2-down", 0.25),
    ("eyes/l-eye-height1-incr", 0.35), ("eyes/r-eye-height1-incr", 0.3),
    ("eyes/l-eye-height2-incr", 0.3), ("eyes/r-eye-height2-incr", 0.3),
    ("nose/nose-hump-incr", 0.45),
    ("nose/nose-scale-vert-incr", 0.35),
    ("nose/nose-point-down", 0.5),
    ("nose/nose-flaring-incr", 0.3),
    ("nose/nose-width2-incr", 0.25),
    ("nose/nose-volume-incr", 0.2),
    ("mouth/mouth-angles-down", 0.35),
    ("mouth/mouth-upperlip-volume-decr", 0.6),
    ("mouth/mouth-lowerlip-volume-decr", 0.45),
    ("mouth/mouth-laugh-lines-out", 0.4),
    ("mouth/mouth-scale-horiz-incr", 0.1),
    ("chin/chin-prominent-incr", 0.25),
    ("chin/chin-width-incr", 0.2),
    ("chin/chin-cleft-incr", 0.15),
    ("ears/l-ear-scale-vert-incr", 0.55), ("ears/r-ear-scale-vert-incr", 0.45),
    ("ears/l-ear-lobe-incr", 0.6), ("ears/r-ear-lobe-incr", 0.5),
    ("ears/l-ear-wing-incr", 0.3),
    ("neck/neck-double-incr", 0.45),
    ("neck/neck-scale-horiz-decr", 0.2),
    ("asym/asym-brown-1-l", 0.4), ("asym/asym-eye-2-r", 0.35), ("asym/asym-nose-1-l", 0.45),
    ("asym/asym-mouth-1-r", 0.35), ("asym/asym-jaw-1-l", 0.3), ("asym/asym-ear-2-r", 0.4),
]

# Units baked into the neutral face (an alert old man does not have half-closed eyes by default).
BAKED_UNITS = [("eye-left-opened-up", 0.18), ("eye-right-opened-up", 0.15)]

# The 34 FACS-like units of MakeHuman (CC0) used as the base of our blend shape set.
EXPRESSION_UNITS = [
    "eye-left-closure", "eye-left-opened-up", "eye-left-slit",
    "eye-right-closure", "eye-right-opened-up", "eye-right-slit",
    "eyebrows-left-down", "eyebrows-left-extern-up", "eyebrows-left-inner-up", "eyebrows-left-up",
    "eyebrows-right-down", "eyebrows-right-extern-up", "eyebrows-right-inner-up", "eyebrows-right-up",
    "mouth-compression", "mouth-corner-puller", "mouth-depression-retraction", "mouth-depression",
    "mouth-elevation", "mouth-eversion", "mouth-open", "mouth-parling", "mouth-part-later",
    "mouth-protusion", "mouth-pursing", "mouth-retraction", "mouth-upward-retraction",
    "neck-platysma", "nose-compression", "nose-depression",
    "nose-left-dilatation", "nose-left-elevation", "nose-right-dilatation", "nose-right-elevation",
]
