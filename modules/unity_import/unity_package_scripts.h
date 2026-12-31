/**************************************************************************/
/*  unity_package_scripts.h                                               */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#pragma once

#include "core/string/ustring.h"

// Scripts of Unity's own packages (uGUI and TextMesh Pro, Universal Render Pipeline, Cinemachine, Input System, ...). Unity 6
// keeps them in Library/PackageCache, so their .meta files are not in Assets and the GUIDs would look like missing scripts.
// The GUIDs are the same in every project that uses the package; they are listed here with the package and the class name.
namespace UnityPackageScripts {

struct Entry {
	const char *guid;
	const char *package;
	const char *name;
};

static const Entry ENTRIES[] = {
	{ "fe87c0e1cc204ed48ad3b37840f39efc", "com.unity.ugui", "Image" },
	{ "f4688fdb7df04437aeb418b961361dc5", "com.unity.ugui", "TextMeshProUGUI" },
	{ "cfabb0440166ab443bba8876756fdfa9", "com.unity.ugui", "Shadow" },
	{ "4e29b1a8efbd4b44bb3f3716e73f07ff", "com.unity.ugui", "Button" },
	{ "306cc8c2b49d7114eaa3623786fc2126", "com.unity.ugui", "LayoutElement" },
	{ "30649d3a9faa99c48a7b1166b86bf2a0", "com.unity.ugui", "HorizontalLayoutGroup" },
	{ "5f7201a12d95ffc409449d95f23cf332", "com.unity.ugui", "Text" },
	{ "3245ec927659c4140ac4f8d17403cc18", "com.unity.ugui", "ContentSizeFitter" },
	{ "67db9e8f0e2ae9c40bc1e2b64352a6b4", "com.unity.ugui", "Slider" },
	{ "073797afb82c5a1438f328866b10b3f0", "com.unity.render-pipelines.universal", "Light2D" },
	{ "59f8146938fff824cb5fd77236b75775", "com.unity.ugui", "VerticalLayoutGroup" },
	{ "e19747de3f5aca642ab2be37e372fb86", "com.unity.ugui", "Outline" },
	{ "0cd44c1031e13a943bb63640046fad76", "com.unity.ugui", "CanvasScaler" },
	{ "dc42784cf147c0c48a680349fa168899", "com.unity.ugui", "GraphicRaycaster" },
	{ "474bcb49853aa07438625e644c072ee6", "com.unity.render-pipelines.universal", "UniversalAdditionalLightData" },
	{ "31a19414c41e5ae4aae2af33fee712f6", "com.unity.ugui", "Mask" },
	{ "a79441f348de89743a2939f4d699eac1", "com.unity.render-pipelines.universal", "UniversalAdditionalCameraData" },
	{ "1344c3c82d62a2a41a3576d8abb8e3ea", "com.unity.ugui", "RawImage" },
	{ "3312d7739989d2b4e91e6319e9a96d76", "com.unity.ugui", "RectMask2D" },
	{ "1aa08ab6e0800fa44ae55d278d1423e3", "com.unity.ugui", "ScrollRect" },
	{ "13b75c95f34a00d4e8c04f76b73312e6", "com.unity.2d.tilemap.extras", "AnimatedTile" },
	{ "8a8695521f0d02e499659fee002a26c2", "com.unity.ugui", "GridLayoutGroup" },
	{ "76c392e42b5098c458856cdf6ecaaaa1", "com.unity.ugui", "EventSystem" },
	{ "172515602e62fb746b5d573b38a5fe58", "com.unity.render-pipelines.core", "Volume" },
	{ "7db70e0ea77f5ac47a8f4565a9406397", "com.unity.render-pipelines.universal", "ShadowCaster2D" },
	{ "d7fd9488000d3734a9e00ee676215985", "com.unity.render-pipelines.core", "VolumeProfile" },
	{ "72ece51f2901e7445ab60da3685d6b5f", "com.unity.cinemachine", "CinemachineBrain" },
	{ "71c1514a6bd24e1e882cebbe1904ce04", "com.unity.ugui", "TMP_FontAsset" },
	{ "0b2db86121404754db890f4c8dfe81b2", "com.unity.render-pipelines.universal", "Bloom" },
	{ "9085046f02f69544eb97fd06b6048fe2", "com.unity.ugui", "Toggle" },
	{ "899c54efeace73346a0a16faa3afe726", "com.unity.render-pipelines.universal", "Vignette" },
	{ "2da0c512f12947e489f739169773d7ca", "com.unity.ugui", "TMP_InputField" },
	{ "66f335fb1ffd8684294ad653bf1c7564", "com.unity.render-pipelines.universal", "ColorAdjustments" },
	{ "f9dfa5b682dcd46bda6128250e975f58", "com.unity.cinemachine", "CinemachineCamera" },
	{ "058cba836c1846c3aa1c5fd2e28aea77", "com.unity.ugui", "TMP_SubMeshUI" },
	{ "00b2d199b96b516448144ab30fb26aed", "com.unity.cinemachine", "CinemachineImpulseListener" },
	{ "2a4db7a114972834c8e4117be1d82ba3", "com.unity.ugui", "Scrollbar" },
	{ "c01700fd266d6914ababb731e09af2eb", "com.unity.render-pipelines.universal", "DepthOfField" },
	{ "81180773991d8724ab7f2d216912b564", "com.unity.render-pipelines.universal", "ChromaticAberration" },
	{ "ccf1aba9553839d41ae37dd52e9ebcce", "com.unity.render-pipelines.universal", "MotionBlur" },
	{ "d199490a83bb2b844b9695cbf13b01ef", "com.unity.ugui", "InputField" },
	{ "c5e1dc532bcb41949b58bc4f2abfbb7e", "com.unity.render-pipelines.universal", "LensDistortion" },
	{ "4f231c4fb786f3946a6b90b886c48677", "com.unity.ugui", "StandaloneInputModule" },
	{ "68bb026fafb42b14791938953eaace77", "com.unity.cinemachine", "CinemachineBasicMultiChannelPerlin" },
	{ "9d1514134bc4fbd41bb739b1b9a49231", "com.unity.2d.tilemap.extras", "RuleTile" },
	{ "b617507da6d07e749b7efdb34e1173e1", "com.unity.cinemachine", "CinemachineFollow" },
	{ "9541d86e2fd84c1d9990edf0852d74ab", "com.unity.ugui", "TextMeshPro" },
	{ "01614664b831546d2ae94a42149d80ac", "com.unity.inputsystem", "InputSystemUIInputModule" },
	{ "d0b148fe25e99eb48b9724523833bab1", "com.unity.ugui", "EventTrigger" },
	{ "f38bda98361e1de48a4ca2bd86ea3c17", "com.unity.cinemachine", "CinemachineRotationComposer" },
	{ "cdfbdbb87d3286943a057f7791b43141", "com.unity.render-pipelines.universal", "ChannelMixer" },
	{ "e52de21a22b6dd44c9cc19f810c65059", "com.unity.timeline", "SignalReceiver" },
	{ "5485954d14dfb9a4c8ead8edb0ded5b1", "com.unity.render-pipelines.universal", "LiftGammaGain" },
	{ "29fa0085f50d5e54f8144f766051a691", "com.unity.render-pipelines.universal", "FilmGrain" },
	{ "558a8e2b6826cf840aae193990ba9f2e", "com.unity.render-pipelines.universal", "ShadowsMidtonesHighlights" },
	{ "57c008f954fe54a8bb972de1018a2cb8", "com.unity.2d.animation", "SpriteSkin" },
	{ "180ecf9b41d478f468eb3e9083753217", "com.unity.cinemachine", "CinemachineImpulseSource" },
	{ "fb60a22f311433c4c962b888d1393f88", "com.unity.render-pipelines.universal", "PaniniProjection" },
	{ "97c23e3b12dc18c42a140437e53d3951", "com.unity.render-pipelines.universal", "Tonemapping" },
	{ "221518ef91623a7438a71fef23660601", "com.unity.render-pipelines.universal", "WhiteBalance" },
	{ "f453f694addf4275988fac205bc91968", "com.unity.cinemachine", "CinemachineConfiner2D" },
	{ "3eb4b772797da9440885e8bd939e9560", "com.unity.render-pipelines.universal", "ColorCurves" },
	{ "ac0b09e7857660247b1477e93731de29", "com.unity.cinemachine", "CinemachinePipeline" },
	{ "45e653bab7fb20e499bda25e1b646fea", "com.unity.cinemachine", "CinemachineVirtualCamera" },
	{ "2ec995e51a6e251468d2a3fd8a686257", "com.unity.render-pipelines.universal", "UniversalRenderPipelineGlobalSettings" },
	{ "de640fe3d0db1804a85f9fc8f5cadab6", "com.unity.render-pipelines.universal", "UniversalRendererData" },
	{ "bf2edee5c58d82540a51f03df9d42094", "com.unity.render-pipelines.universal", "UniversalRenderPipelineAsset" },
	{ "0d0b652f32a2cc243917e4028fa0f046", "com.unity.ugui", "Dropdown" },
	{ "c88f5cead0c0b2a4eb05b5900433f8d1", "com.unity.render-pipelines.universal", "PixelPerfectCamera" },
	{ "8a410b213209442fb15a69799f0240a5", "com.unity.ugui", "PanelEventHandler" },
	{ "7b743370ac3e4ec2a1668f5455a8ef8a", "com.unity.ugui", "TMP_Dropdown" },
	{ "1a8a05de0ac134f4f9d01bef6b9da077", "com.unity.cinemachine", "CinemachinePixelPerfect" },
	{ "06437c1ff663d574d9447842ba0a72e4", "com.unity.render-pipelines.universal", "ScreenSpaceLensFlare" },
	{ "e021b4c809a781e468c2988c016ebbea", "com.unity.render-pipelines.universal", "ColorLookup" },
	{ "70afe9e12c7a7ed47911bb608a23a8ff", "com.unity.render-pipelines.universal", "SplitToning" },
	{ "6bd486065ce11414fa40e631affc4900", "com.unity.render-pipelines.core", "ProbeVolumesOptions" },
	{ "a5969901aa40942499363f92e3787110", "com.unity.cinemachine", "CinemachineFixedSignal" },
	{ "b7f59e54f2bfd184b9dd451a678d089b", "com.unity.cinemachine", "NoiseSettings" },
	{ "2705215ac5b84b70bacc50632be6e391", "com.unity.ugui", "TMP_Settings" },
	{ "84a92b25f83d49b9bc132d206b370281", "com.unity.ugui", "TMP_SpriteAsset" },
	{ "ab2114bdc8544297b417dfefe9f1e410", "com.unity.ugui", "TMP_StyleSheet" },
	{ "56666c5a40171f54783dd416a44f42bf", "com.unity.ugui", "Physics2DRaycaster" },
	{ "e9d677f1681015749b15c436eec6d880", "com.unity.inputsystem", "OnScreenStick" },
	{ "62899f850307741f2a39c98a8b639597", "com.unity.inputsystem", "PlayerInput" },
	{ "6d54531977ecb194c95e2d3aa7a5d72a", "com.unity.inputsystem", "OnScreenButton" },
	{ "fa7155796051b734daa718462081dc5f", "com.unity.cinemachine", "CinemachineTransposer" },
	{ "11145981673336645838492a2d98e247", "com.unity.render-pipelines.universal", "Renderer2DData" },
	{ "c46f07b5ed07e4e92aa78254188d3d10", "com.unity.inputsystem", "InputSettings" },
};

// The entry of a script GUID, or nullptr when it is not a known package script.
inline const Entry *find(const String &p_guid) {
	if (p_guid.length() != 32) {
		return nullptr;
	}
	for (const Entry &e : ENTRIES) {
		if (p_guid == e.guid) {
			return &e;
		}
	}
	return nullptr;
}

} // namespace UnityPackageScripts
