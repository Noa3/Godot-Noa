// More of the Unity surface that scripts call: scene utility, ui helpers, event execution, enums. Members follow the public
// Unity documentation; nothing is copied.
using System;
using System.Collections.Generic;
using System.Linq;
using UnityEngine.EventSystems;

namespace UnityEngine
{
    public enum DeviceType { Unknown, Handheld, Console, Desktop }
    public enum BatteryStatus { Unknown, Charging, Discharging, NotCharging, Full }
    public enum QueryTriggerInteraction { UseGlobal, Ignore, Collide }
    public enum FFTWindow { Rectangular, Triangle, Hamming, Hanning, Blackman, BlackmanHarris }
    public enum AudioSourceCurveType { CustomRolloff, SpatialBlend, ReverbZoneMix, Spread }

    public enum HumanBodyBones
    {
        Hips, LeftUpperLeg, RightUpperLeg, LeftLowerLeg, RightLowerLeg, LeftFoot, RightFoot, Spine, Chest, Neck, Head,
        LeftShoulder, RightShoulder, LeftUpperArm, RightUpperArm, LeftLowerArm, RightLowerArm, LeftHand, RightHand,
        LeftToes, RightToes, LeftEye, RightEye, Jaw,
        LeftThumbProximal, LeftThumbIntermediate, LeftThumbDistal, LeftIndexProximal, LeftIndexIntermediate, LeftIndexDistal,
        LeftMiddleProximal, LeftMiddleIntermediate, LeftMiddleDistal, LeftRingProximal, LeftRingIntermediate, LeftRingDistal,
        LeftLittleProximal, LeftLittleIntermediate, LeftLittleDistal,
        RightThumbProximal, RightThumbIntermediate, RightThumbDistal, RightIndexProximal, RightIndexIntermediate, RightIndexDistal,
        RightMiddleProximal, RightMiddleIntermediate, RightMiddleDistal, RightRingProximal, RightRingIntermediate, RightRingDistal,
        RightLittleProximal, RightLittleIntermediate, RightLittleDistal,
        UpperChest, LastBone,
    }

    public sealed class LightmapData { public Texture2D lightmapColor { get; set; } public Texture2D lightmapDir { get; set; } public Texture2D shadowMask { get; set; } }
    public enum LightmapsMode { NonDirectional, CombinedDirectional }
    public class LightProbes : Object { public int count => 0; public int cellCount => 0; }

    public static class LightmapSettings
    {
        public static LightmapData[] lightmaps { get; set; } = new LightmapData[0];
        public static LightmapsMode lightmapsMode { get; set; } = LightmapsMode.NonDirectional;
        public static LightProbes lightProbes { get; set; }
    }

}

namespace UnityEngine.SceneManagement
{
    // The scenes of the build (EditorBuildSettings) by index and path.
    public static class SceneUtility
    {
        static string[] Scenes => Godot.ProjectSettings.HasSetting("unity_import/build_scenes") ? (string[])Godot.ProjectSettings.GetSetting("unity_import/build_scenes").AsStringArray() : new string[0];
        public static string GetScenePathByBuildIndex(int buildIndex) { var s = Scenes; return buildIndex >= 0 && buildIndex < s.Length ? s[buildIndex].Replace("res://", "") : ""; }
        public static int GetBuildIndexByScenePath(string scenePath)
        {
            var s = Scenes;
            for (int i = 0; i < s.Length; i++)
            {
                string p = s[i].Replace("res://", "");
                if (p == scenePath || s[i] == scenePath || System.IO.Path.GetFileNameWithoutExtension(p) == scenePath || p == scenePath + ".unity") return i;
            }
            return -1;
        }
    }
}

namespace UnityEngine
{
    public static class RectTransformUtility
    {
        // The point in the rectangle's local space (origin at its pivot, y up) under a screen point (y up, like Input.mousePosition).
        public static bool ScreenPointToLocalPointInRectangle(RectTransform rect, Vector2 screenPoint, Camera cam, out Vector2 localPoint)
        {
            localPoint = Vector2.zero;
            if (rect == null || rect.gameObject.node is not Godot.Control c) return false;
            float h = UnityRuntime.Tree?.Root.Size.Y ?? 0;
            var screen = new Godot.Vector2(screenPoint.x, h - screenPoint.y);
            var local = c.GetGlobalTransformWithCanvas().AffineInverse() * screen;
            var pivot = new Godot.Vector2(c.PivotOffsetRatio.X * c.Size.X, c.PivotOffsetRatio.Y * c.Size.Y);
            local -= pivot;
            localPoint = new Vector2(local.X, -local.Y);
            return true;
        }
        public static bool ScreenPointToWorldPointInRectangle(RectTransform rect, Vector2 screenPoint, Camera cam, out Vector3 worldPoint)
        {
            worldPoint = new Vector3(screenPoint.x, screenPoint.y, 0);
            return rect != null;
        }
        public static bool RectangleContainsScreenPoint(RectTransform rect, Vector2 screenPoint, Camera cam)
        {
            if (rect == null || rect.gameObject.node is not Godot.Control c) return false;
            float h = UnityRuntime.Tree?.Root.Size.Y ?? 0;
            return c.GetGlobalRect().HasPoint(new Godot.Vector2(screenPoint.x, h - screenPoint.y));
        }
        public static Vector2 WorldToScreenPoint(Camera cam, Vector3 worldPoint) => cam != null ? (Vector2)cam.WorldToScreenPoint(worldPoint) : (Vector2)worldPoint;
        public static Ray ScreenPointToRay(Camera cam, Vector2 screenPos) => cam != null ? cam.ScreenPointToRay(screenPos) : new Ray(screenPos, new Vector3(0, 0, 1));
        public static Vector2 PixelAdjustPoint(Vector2 point, Transform elementTransform, Canvas canvas) => new Vector2(Mathf.Round(point.x), Mathf.Round(point.y));
        public static Rect PixelAdjustRect(RectTransform rectTransform, Canvas canvas) => rectTransform != null ? rectTransform.rect : default;
    }
}

namespace UnityEngine.EventSystems
{
    // Runs an event handler interface on the components of an object (the scripts' own handlers included).
    public static class ExecuteEvents
    {
        public delegate void EventFunction<T1>(T1 handler, BaseEventData eventData);

        public static T ValidateEventData<T>(BaseEventData data) where T : class => data as T ?? throw new ArgumentException("Event data is not of the expected type " + typeof(T).Name);

        static IEnumerable<T> Handlers<T>(GameObject target) where T : IEventSystemHandler
        {
            if (target == null) yield break;
            foreach (var c in target.GetComponents<Component>()) if (c is T t) yield return t;
            var scripts = target.AllComponents();
            foreach (var c in scripts) if (c is T t2) yield return t2;
        }

        public static bool Execute<T>(GameObject target, BaseEventData eventData, EventFunction<T> functor) where T : IEventSystemHandler
        {
            bool any = false;
            var seen = new HashSet<object>();
            foreach (var h in Handlers<T>(target))
            {
                if (!seen.Add(h)) continue;
                if (h is Behaviour b && !b.enabled) continue;
                functor(h, eventData);
                any = true;
            }
            return any;
        }

        public static GameObject ExecuteHierarchy<T>(GameObject root, BaseEventData eventData, EventFunction<T> callbackFunction) where T : IEventSystemHandler
        {
            for (var t = root?.transform; t != null; t = t.parent)
                if (Execute(t.gameObject, eventData, callbackFunction)) return t.gameObject;
            return null;
        }

        public static bool CanHandleEvent<T>(GameObject go) where T : IEventSystemHandler => Handlers<T>(go).Any();

        public static GameObject GetEventHandler<T>(GameObject root) where T : IEventSystemHandler
        {
            for (var t = root?.transform; t != null; t = t.parent)
                if (CanHandleEvent<T>(t.gameObject)) return t.gameObject;
            return null;
        }

        public static EventFunction<IPointerClickHandler> pointerClickHandler => (h, e) => h.OnPointerClick((PointerEventData)e);
        public static EventFunction<IPointerDownHandler> pointerDownHandler => (h, e) => h.OnPointerDown((PointerEventData)e);
        public static EventFunction<IPointerUpHandler> pointerUpHandler => (h, e) => h.OnPointerUp((PointerEventData)e);
        public static EventFunction<IPointerEnterHandler> pointerEnterHandler => (h, e) => h.OnPointerEnter((PointerEventData)e);
        public static EventFunction<IPointerExitHandler> pointerExitHandler => (h, e) => h.OnPointerExit((PointerEventData)e);
        public static EventFunction<IBeginDragHandler> beginDragHandler => (h, e) => h.OnBeginDrag((PointerEventData)e);
        public static EventFunction<IDragHandler> dragHandler => (h, e) => h.OnDrag((PointerEventData)e);
        public static EventFunction<IEndDragHandler> endDragHandler => (h, e) => h.OnEndDrag((PointerEventData)e);
        public static EventFunction<IDropHandler> dropHandler => (h, e) => h.OnDrop((PointerEventData)e);
        public static EventFunction<IScrollHandler> scrollHandler => (h, e) => h.OnScroll((PointerEventData)e);
        public static EventFunction<ISelectHandler> selectHandler => (h, e) => h.OnSelect(e);
        public static EventFunction<IDeselectHandler> deselectHandler => (h, e) => h.OnDeselect(e);
        public static EventFunction<ISubmitHandler> submitHandler => (h, e) => h.OnSubmit(e);
        public static EventFunction<ICancelHandler> cancelHandler => (h, e) => h.OnCancel(e);
    }
}
