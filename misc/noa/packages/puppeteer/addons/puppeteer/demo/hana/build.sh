#!/bin/sh
# Builds hana.puppet by following addons/puppeteer/skills/create-figure/SKILL.md, nothing else: every step is a command of
# editor/puppet_cli.gd. Run from the project root (the folder with project.godot):
#   sh addons/puppeteer/demo/hana/build.sh [path/to/godot]
# It first draws the layers with make_art.py (Pillow, numpy; about a minute) into a temporary folder.
set -e
GODOT=${1:-godot}
HERE=addons/puppeteer/demo/hana
ART=$(mktemp -d)
FIG=$HERE/hana.puppet
pcli() { "$GODOT" --headless --path . -s res://addons/puppeteer/editor/puppet_cli.gd -- "$@" 2>&1 | grep -v "^GodotN\|^Godot Engine\|ObjectDB\|at: cleanup\|^$" || true; }

"$GODOT" --headless --editor --quit --path . >/dev/null 2>&1          # step 0: Godot reads the addon's classes
python3 $HERE/make_art.py "$ART"                                      # step 1: the artwork
rm -f $FIG $HERE/hana_atlas*.png
pcli import-layers "$ART/layers.json" $FIG                            # step 2: import
pcli presets $FIG                                                     # step 3: head, eyes, mouth, breath, hair sway

# step 4: own sliders and key shapes (a layer is moved by a group around it)
pcli call $FIG add_parameter '["ParamBodySway","Body sway","Body",-1,1,0]'
pcli call $FIG set_key_value '["head","translate",["ParamBodySway"],[1],[7,0]]'
pcli call $FIG set_key_value '["head","translate",["ParamBodySway"],[-1],[-7,0]]'
pcli call $FIG set_key_value '["body","translate",["ParamBodySway"],[1],[4,0]]'
pcli call $FIG set_key_value '["body","translate",["ParamBodySway"],[-1],[-4,0]]'
pcli call $FIG add_parameter '["ParamBrowY","Brows up","Eyes",-1,1,0]'
pcli call $FIG add_group '[["head.brow_l"],"Brow L group"]'
pcli call $FIG add_group '[["head.brow_r"],"Brow R group"]'
pcli call $FIG set_key_value '["group","translate",["ParamBrowY"],[1],[0,-9]]'
pcli call $FIG set_key_value '["group","translate",["ParamBrowY"],[-1],[0,6]]'
pcli call $FIG set_key_value '["group_2","translate",["ParamBrowY"],[1],[0,-9]]'
pcli call $FIG set_key_value '["group_2","translate",["ParamBrowY"],[-1],[0,6]]'
pcli call $FIG add_parameter '["ParamMouthForm","Smile","Mouth",-1,1,0]'
pcli call $FIG add_group '[["head.mouth"],"Mouth group"]'
pcli call $FIG set_key_value '["group_3","scale",["ParamMouthForm"],[1],[1.18,1.0]]'
pcli call $FIG set_key_value '["group_3","translate",["ParamMouthForm"],[1],[0,-3]]'
pcli call $FIG set_key_value '["group_3","scale",["ParamMouthForm"],[-1],[0.82,1.0]]'
pcli call $FIG set_key_value '["group_3","translate",["ParamMouthForm"],[-1],[0,4]]'

# step 5: hair and skirt that swing, each one drawn strand bent along a curve
pcli call $FIG add_chain '["hair_l",[{"param":"ParamAngleX","weight":1.0,"kind":"x"},{"param":"ParamAngleZ","weight":1.2,"kind":"angle"},{"param":"ParamBodySway","weight":1.0,"kind":"x"}],[],{"segments":5,"length":560,"stiffness":"low","drag":0.3,"reach":110,"tilt":22,"bend":"preset_hair_curve"}]'
pcli call $FIG add_chain '["hair_r",[{"param":"ParamAngleX","weight":1.0,"kind":"x"},{"param":"ParamAngleZ","weight":1.2,"kind":"angle"},{"param":"ParamBodySway","weight":1.0,"kind":"x"}],[],{"segments":5,"length":560,"stiffness":"low","drag":0.3,"reach":110,"tilt":22,"bend":"preset_hair_curve_2"}]'
pcli call $FIG add_curve '[["body.skirt"],5,true]'
pcli call $FIG add_chain '["skirt",[{"param":"ParamBodySway","weight":1.4,"kind":"x"},{"param":"ParamAngleX","weight":0.4,"kind":"x"}],[],{"segments":3,"length":230,"stiffness":"mid","drag":0.4,"reach":50,"tilt":14,"bend":"curve"}]'

# step 6: expressions and motions
pcli call $FIG add_expression '["happy",0.3]'
pcli call $FIG set_expression_entry '["happy","ParamMouthForm","add",0.9]'
pcli call $FIG set_expression_entry '["happy","ParamBrowY","add",0.4]'
pcli call $FIG set_expression_entry '["happy","ParamEyeLOpen","multiply",0.75]'
pcli call $FIG set_expression_entry '["happy","ParamEyeROpen","multiply",0.75]'
pcli call $FIG add_expression '["sad",0.3]'
pcli call $FIG set_expression_entry '["sad","ParamMouthForm","add",-0.8]'
pcli call $FIG set_expression_entry '["sad","ParamBrowY","add",-0.7]'
pcli call $FIG add_expression '["surprised",0.2]'
pcli call $FIG set_expression_entry '["surprised","ParamMouthOpenY","add",0.7]'
pcli call $FIG set_expression_entry '["surprised","ParamBrowY","add",1.0]'
pcli call $FIG add_motion '["idle",6.0,true]'
for key in "ParamAngleX 0 0" "ParamAngleX 1.5 7" "ParamAngleX 3 0" "ParamAngleX 4.5 -7" "ParamAngleX 6 0" \
           "ParamAngleZ 0 0" "ParamAngleZ 2 3" "ParamAngleZ 4 -3" "ParamAngleZ 6 0" \
           "ParamBreath 0 0" "ParamBreath 1.5 1" "ParamBreath 3 0" "ParamBreath 4.5 1" "ParamBreath 6 0" \
           "ParamBodySway 0 0" "ParamBodySway 1.5 0.5" "ParamBodySway 3 0" "ParamBodySway 4.5 -0.5" "ParamBodySway 6 0"; do
  set -- $key
  pcli call $FIG set_motion_key "[\"idle\",\"$1\",$2,$3]" >/dev/null
done
pcli call $FIG set_curve_interp '["idle","ParamAngleX","smooth"]'
pcli call $FIG set_curve_interp '["idle","ParamAngleZ","smooth"]'
pcli call $FIG set_curve_interp '["idle","ParamBreath","smooth"]'
pcli call $FIG set_curve_interp '["idle","ParamBodySway","smooth"]'
pcli call $FIG add_motion '["nod",1.4,false]'
for key in "0 0" "0.35 14" "0.7 0" "1.05 9" "1.4 0"; do
  set -- $key
  pcli call $FIG set_motion_key "[\"nod\",\"ParamAngleY\",$1,$2]" >/dev/null
done
pcli call $FIG set_curve_interp '["nod","ParamAngleY","smooth"]'
pcli call $FIG add_motion '["shake",1.6,false]'
for key in "0 0" "0.25 -22" "0.65 22" "1.05 -16" "1.6 0"; do
  set -- $key
  pcli call $FIG set_motion_key "[\"shake\",\"ParamAngleX\",$1,$2]" >/dev/null
done
pcli call $FIG set_curve_interp '["shake","ParamAngleX","smooth"]'

# step 7: check
pcli validate $FIG
pcli check $FIG
