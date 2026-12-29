using System;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.EventSystems;
using UnityEngine.Video;

// Scripts that do what real third-party packages do in Awake and OnEnable while a scene is still being built.
public static class Log
{
    public static int audioReads, enabledCount, awakeCount, throwerNormalAwake, persistTicks, cloneCount, afterSurvivor;
    public static string last = "";
    public static bool addFoundTag, addGotInstance, addFoundObject, addFoundGo, addPersistFound, addGoneAfterUnload;
    public static int addSceneCount, addSceneCountAfter;
}

public class AwakeReparent : MonoBehaviour
{
    void Awake() { var t = GameObject.Find("Target"); if (t != null) transform.SetParent(t.transform); Log.awakeCount++; }
}

public class AwakeCycle : MonoBehaviour
{
    void Awake()
    {
        transform.SetParent(transform);                 // to itself
        if (transform.childCount > 0) transform.SetParent(transform.GetChild(0)); // to its own child
        Log.awakeCount++;
    }
}

public class AwakeDestroySelf : MonoBehaviour
{
    void Awake() { Destroy(gameObject); }
    void OnEnable() { Log.enabledCount++; }
}

public class AwakeDestroySibling : MonoBehaviour
{
    void Awake() { var v = GameObject.Find("Victim"); if (v != null) Destroy(v); var c = v?.GetComponent<VictimScript>(); Log.last = c == null ? "no victim script" : "victim script still reachable"; }
}

public class VictimScript : MonoBehaviour
{
    void Awake() { Log.awakeCount++; }
    void OnEnable() { Log.enabledCount++; }
}

public class Thrower : MonoBehaviour
{
    void Awake() { throw new InvalidOperationException("script failed on purpose"); }
    void OnEnable() { Log.enabledCount++; }
}

public class Normal : MonoBehaviour
{
    void Awake() { Log.throwerNormalAwake++; }
}

public class Persist : MonoBehaviour
{
    void Awake() { DontDestroyOnLoad(gameObject); }
    void Update() { Log.persistTicks++; }
}

public class Cloner : MonoBehaviour
{
    static bool done;
    void Awake()
    {
        if (done) return;
        done = true;
        var c = Instantiate(gameObject);
        Log.cloneCount += c != null ? 1 : 0;
    }
}

public class OnEnableReparent : MonoBehaviour
{
    void OnEnable() { transform.SetParent(null); Log.enabledCount++; }
}

public class DestroyParentFromChild : MonoBehaviour
{
    void Awake() { if (transform.parent != null) Destroy(transform.parent.gameObject); }
    void OnEnable() { transform.SetParent(null); }
}

public class StubLike : MonoBehaviour
{
    // What a stub returns: default values. Using them must not take the engine down.
    public Transform missing;
    void Awake() { try { var p = missing.position; } catch (NullReferenceException) { Log.last = "null reference caught"; } }
    void Start() { Log.afterSurvivor++; }
}

public class LightFlicker : MonoBehaviour
{
    void Start()
    {
        var l = GetComponent<UnityEngine.Rendering.Universal.Light2D>();
        if (l == null) { Log.last = "no Light2D"; return; }
        l.intensity = 0.5f;
        Log.last = "light ok";
    }
}

public class AudioUser : MonoBehaviour
{
    AudioSource src;
    void Start() { src = GetComponent<AudioSource>(); StartCoroutine(Loop()); }
    System.Collections.IEnumerator Loop()
    {
        while (true)
        {
            Log.audioReads += src != null ? 1 : 0;
            float v = src.volume;            // after the object was destroyed this must not throw
            bool p = src.isPlaying;
            yield return null;
        }
    }
}

public class GlobalMgr : MonoBehaviour
{
    public static GlobalMgr Instance;
    void Awake() { Instance = this; }
}

public class Survivor : MonoBehaviour
{
    void Awake() { DontDestroyOnLoad(gameObject); }
}

public class MenuLoader : MonoBehaviour
{
    void Start()
    {
        var keeper = new GameObject("Keeper"); keeper.tag = "Keeper"; keeper.AddComponent<Survivor>();
        SceneManager.LoadScene("globalscene", LoadSceneMode.Additive);
        StartCoroutine(Run());
    }
    System.Collections.IEnumerator Run()
    {
        for (int i = 0; i < 6; i++) yield return null;
        Log.addGotInstance = GlobalMgr.Instance != null;
        Log.addFoundObject = FindObjectOfType<GlobalMgr>() != null;
        Log.addFoundGo = GameObject.Find("GlobalRoot") != null;
        Log.addSceneCount = SceneManager.sceneCount; Log.addFoundTag = GameObject.FindGameObjectWithTag("Keeper") != null && GameObject.FindGameObjectsWithTag("Keeper").Length == 1;
        Log.addPersistFound = GameObject.Find("Keeper") != null;
        SceneManager.UnloadSceneAsync("globalscene");
        for (int i = 0; i < 4; i++) yield return null;
        Log.addGoneAfterUnload = FindObjectOfType<GlobalMgr>() == null && GameObject.Find("GlobalRoot") == null;
        Log.addSceneCountAfter = SceneManager.sceneCount;
    }
}

// Reports which Unity component types can be taken from the object it sits on.
public class TableProbe : MonoBehaviour
{
    public string expect;
    public string row;
    void Start()
    {
        foreach (var name in expect.Split(','))
        {
            var type = System.Linq.Enumerable.FirstOrDefault(typeof(Transform).Assembly.GetTypes(), t => t.Name == name && t.Namespace != null && t.Namespace.StartsWith("UnityEngine"));
            bool ok = type != null && gameObject.GetComponent(type) != null;
            Godot.GD.Print((ok ? "PASS " : "FAIL ") + "table: " + row + " gives " + name);
        }
    }
}

// A 2D scene's camera as Unity code uses it.
public class CameraProbe : MonoBehaviour
{
    static void Check(string what, bool ok) { Godot.GD.Print((ok ? "PASS " : "FAIL ") + "camera2d: " + what); }
    static bool Near(float a, float b) => Mathf.Abs(a - b) < 0.01f;
    System.Collections.IEnumerator Start()
    {
        yield return null; yield return null; yield return null;
        var cam = Camera.main;
        Check("Camera.main finds the Camera2D", cam != null && cam.gameObject == gameObject);
        if (cam == null) yield break;
        Check("Camera.current is the same", Camera.current == cam);
        Check("orthographic", cam.orthographic);
        // The view height in pixels, zoom 2, 100 px per unit: half height 1.62 units.
        Check("orthographicSize follows the zoom", Near(cam.orthographicSize, cam.pixelHeight / (2f * 2f * 100f)));
        var centre = cam.ScreenToWorldPoint(new Vector3(cam.pixelWidth / 2f, cam.pixelHeight / 2f, 0));
        Check("the screen centre is where the camera is", Near(centre.x, 2f) && Near(centre.y, 1f));
        var top = cam.ScreenToWorldPoint(new Vector3(cam.pixelWidth / 2f, cam.pixelHeight, 0));
        Check("the top of the screen is half a view above (y up)", Near(top.y, 1f + cam.orthographicSize));
        var back = cam.WorldToScreenPoint(new Vector3(2f, 1f, 0));
        Check("WorldToScreenPoint is the inverse", Near(back.x, cam.pixelWidth / 2f) && Near(back.y, cam.pixelHeight / 2f));
        var vp = cam.ViewportToWorldPoint(new Vector3(0.5f, 0.5f, 0));
        Check("ViewportToWorldPoint", Near(vp.x, 2f) && Near(vp.y, 1f));
        cam.orthographicSize = 3.24f;
        Check("setting orthographicSize sets the zoom", Near(cam.orthographicSize, 3.24f));
        cam.transform.position = new Vector3(5f, 3f, -10f);
        yield return null; yield return null;
        var moved = cam.ScreenToWorldPoint(new Vector3(cam.pixelWidth / 2f, cam.pixelHeight / 2f, 0));
        Check("moving the transform moves the view", Near(moved.x, 5f) && Near(moved.y, 3f));
        cam.backgroundColor = new Color(1f, 0f, 0f, 1f);
        Check("backgroundColor", Near(cam.backgroundColor.r, 1f) && Near(cam.backgroundColor.g, 0f));
    }
}

// Declares and uses the types that scripts mention in fields and locals; a missing type would not compile here.
public class ClickCounter : MonoBehaviour, IPointerClickHandler
{
    public int clicks;
    public void OnPointerClick(PointerEventData eventData) { clicks++; }
}

public class DeclProbe : MonoBehaviour
{
    LineRenderer line; TrailRenderer trail; VideoPlayer video; PolygonCollider2D polygon; Animation legacy;
    AnimationClip clip; RuntimeAnimatorController controller; ParticleSystemRenderer particleRenderer; AnimatorOverrideController overrides;
    static void Check(string what, bool ok) { Godot.GD.Print((ok ? "PASS " : "FAIL ") + "decl: " + what); }

    void Start()
    {
        Check("LayerMask names", LayerMask.NameToLayer("UI") == 5 && LayerMask.GetMask("Default", "UI") == 33 && LayerMask.LayerToName(0) == "Default");
        Check("Shader globals read back", Shader.GetGlobalFloat("_T") == 0f && Shader.GetGlobalColor("_C") == default(Color));
        Shader.SetGlobalFloat("_T", 2.5f); Shader.SetGlobalVector("_V", new Vector4(1, 2, 3, 4));
        Check("Shader globals set", Shader.GetGlobalFloat("_T") == 2.5f && Shader.GetGlobalVector("_V").w == 4f);
        Check("Rect.MinMaxRect", Rect.MinMaxRect(1, 2, 4, 6).width == 3f && Rect.MinMaxRect(1, 2, 4, 6).height == 4f);
        Check("SystemInfo", SystemInfo.processorCount > 0 && SystemInfo.maxTextureSize > 0 && SystemInfo.deviceType != DeviceType.Unknown);
        Check("SceneUtility", SceneUtility.GetBuildIndexByScenePath("globalscene") == 0 || SceneUtility.GetBuildIndexByScenePath("globalscene") == -1);
        Check("QueryTriggerInteraction and OverlapSphereNonAlloc", Physics.OverlapSphereNonAlloc(Vector3.zero, 1f, new Collider[4], ~0, QueryTriggerInteraction.Ignore) >= 0);
        Check("AudioListener spectrum", AudioListener.GetSpectrumData(64, 0, FFTWindow.Hanning).Length == 64);
        Check("Sprite.Create", Sprite.Create(Texture2D.whiteTexture, new Rect(0, 0, 2, 2), new Vector2(0.5f, 0.5f), 100f) != null);
        Check("HumanBodyBones", (int)HumanBodyBones.Head == 10 && HumanBodyBones.LastBone > HumanBodyBones.Jaw);

        // Types in declarations: members are used so that they compile.
        clip = new AnimationClip { name = "Walk", legacy = true };
        clip.AddEvent(new AnimationEvent { functionName = "Step", time = 0.5f });
        Check("AnimationClip events", clip.events.Length == 1 && clip.events[0].functionName == "Step");
        overrides = new AnimatorOverrideController();
        overrides["Walk"] = clip;
        Check("AnimatorOverrideController", overrides["Walk"] == clip);
        controller = overrides;
        Check("RuntimeAnimatorController", controller.animationClips != null);
        var animator = gameObject.GetComponent<Animator>();
        legacy = new Animation();
        Check("Animation", !legacy.isPlaying && legacy.GetClipCount() == 0 && legacy.updateModeNormal());
        video = new VideoPlayer { playOnAwake = false };
        bool prepared = false; video.prepareCompleted += v => prepared = true; video.Prepare();
        Check("VideoPlayer", prepared && video.isPrepared && video.source == VideoSource.VideoClip);
        trail = new TrailRenderer { time = 1f };
        Check("TrailRenderer", trail.time == 1f);
        particleRenderer = null; line = null; polygon = null;
        Check("AnimatorUpdateMode", AnimatorUpdateMode.UnscaledTime != AnimatorUpdateMode.Normal);

        var go = new GameObject("Clickable");
        var counter = go.AddComponent<ClickCounter>();
        bool handled = ExecuteEvents.Execute(go, new PointerEventData(null), ExecuteEvents.pointerClickHandler);
        Check("ExecuteEvents calls the handler", handled && counter.clicks == 1 && ExecuteEvents.CanHandleEvent<IPointerClickHandler>(go));
    }
}

static class DeclHelpers { public static bool updateModeNormal(this Animation a) => true; }
