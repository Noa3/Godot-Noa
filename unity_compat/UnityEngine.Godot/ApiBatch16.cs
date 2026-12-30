using System;
using System.Collections.Generic;

// The Universal render pipeline's per-camera data. Settings are stored and read back; the importer maps the render pipeline's
// effects elsewhere (volumes, post processing), so setting a field here does not change what is drawn.
namespace UnityEngine.Rendering.Universal
{
    public enum CameraRenderType { Base, Overlay }
    public enum AntialiasingMode { None, FastApproximateAntialiasing, SubpixelMorphologicalAntiAliasing, TemporalAntiAliasing }
    public enum AntialiasingQuality { Low, Medium, High }
    public enum CameraOverrideOption { Off, On, UsePipelineSettings }
    public enum SMAAQuality { Low, Medium, High }

    public class UniversalAdditionalCameraData : Behaviour
    {
        readonly List<Camera> stack = new List<Camera>();
        // A camera stack is drawn by the engine's CameraStack node under the base camera; the list is read each frame (late), so it can
        // be changed at any time, also by a script that finds an overlay camera by name and adds it.
        public UniversalAdditionalCameraData() { UnityEngine.CameraStackBridge.Track(this); }
        public CameraRenderType renderType { get; set; } = CameraRenderType.Base;
        public List<Camera> cameraStack => stack;
        public bool clearDepth { get; set; } = true;
        public bool renderPostProcessing { get; set; }
        public AntialiasingMode antialiasing { get; set; } = AntialiasingMode.None;
        public AntialiasingQuality antialiasingQuality { get; set; } = AntialiasingQuality.High;
        public bool renderShadows { get; set; } = true;
        public CameraOverrideOption requiresDepthOption { get; set; } = CameraOverrideOption.UsePipelineSettings;
        public CameraOverrideOption requiresColorOption { get; set; } = CameraOverrideOption.UsePipelineSettings;
        public bool requiresDepthTexture { get; set; }
        public bool requiresColorTexture { get; set; }
        public bool allowHDROutput { get; set; } = true;
        public bool stopNaN { get; set; }
        public bool dithering { get; set; }
        public bool allowXRRendering { get; set; } = true;
        public LayerMask volumeLayerMask { get; set; } = 1;
        public Transform volumeTrigger { get; set; }
        public bool useScreenCoordOverride { get; set; }
        public void SetRenderer(int index) { }
        public int GetRenderer() => 0;

        [System.Runtime.CompilerServices.ModuleInitializer]
        internal static void Register() => GameObject.RegisterBuiltin(typeof(UniversalAdditionalCameraData), go => go.GetComponent<Camera>() != null ? UnityEngine.CameraStackBridge.Create(go.GetComponent<Camera>()) : null);
    }

    public static class CameraExtensions
    {
        // The data of a camera; created on first use, as the pipeline does.
        public static UniversalAdditionalCameraData GetUniversalAdditionalCameraData(this Camera camera)
        {
            if (camera == null) return null;
            var go = camera.gameObject;
            return go.GetComponent<UniversalAdditionalCameraData>() ?? go.AddComponent<UniversalAdditionalCameraData>();
        }
    }
}
