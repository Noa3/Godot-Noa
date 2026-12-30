using System.Collections;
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
    public static bool cloneOk;
    public static bool notLoadedInvalid, loadedValid, unloadedInvalid, destroyedIsNull;
    public static bool invokeOk, componentOk;
    public static string activeEvents = ""; public static bool asyncLoadPending, asyncLoadDone, unloadPending, unloadDone;
    public static bool addActiveSet, addActiveBack, queriesRan, patchOk;
    public static string addActiveName = "";
    public static string quitOrder = ""; public static string mouseLog = ""; public static int visible, invisible;
    public static int coStart = -1, coFirst = -1, coSecond = -1, coCustom = -1, coNamed, coInvoked;
    public static bool coCustomFlag;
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

// Fields that an animation clip drives (curves on script fields): copied in before LateUpdate.
public class AnimatedFieldUser : MonoBehaviour
{
    [SerializeField] float currentDirection;
    int currentFrame;
    public Color tint = new Color(1f, 1f, 1f, 1f);
    int applied;
    void OnDidApplyAnimationProperties() { applied++; }
    void LateUpdate() { Log.last = $"animated {currentDirection} {currentFrame} {tint.g:0.#} {tint.a:0.#} {(applied > 0 ? "applied" : "never")}"; }
}

// Receives animation events: a method without parameter and one with an int that has a default.
public class EventUser : MonoBehaviour
{
    int footsteps, oneShots, lastNumber = -1;
    void PlayFootstep() { footsteps++; Log.last = $"events {footsteps} {oneShots} {lastNumber}"; }
    void CallEventOneShot(int number = 0) { oneShots++; lastNumber = number; Log.last = $"events {footsteps} {oneShots} {lastNumber}"; }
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

public class CloneData : ScriptableObject
{
    public int count = 3;
    public System.Collections.Generic.List<string> names = new System.Collections.Generic.List<string> { "a", "b" };
}

public class GlobalMgr : MonoBehaviour
{
    public static GlobalMgr Instance;
    void Awake() { Instance = this; }
}

// A singleton below a scene root that persists only itself, and a plain object next to it.
public class Quiet : MonoBehaviour { }
public class Persister : MonoBehaviour { void Awake() { DontDestroyOnLoad(gameObject); } }

// Many persistent objects in one scene (two with the same name), each counting its Awake.
public class Counter : MonoBehaviour { public static int awakes; void Awake() { awakes++; DontDestroyOnLoad(gameObject); } }

// A manager that fills a reference in Awake from a component on an inactive object two levels below it.
public class DeepChild : MonoBehaviour { }
public class DeepSeeker : MonoBehaviour
{
    public static int foundInAwake = -1;
    void Awake() { foundInAwake = GetComponentInChildren<DeepChild>(true) != null ? 1 : 0; }
}

// Like a dialogue manager: detaches itself from its scene and persists.
public class Detacher : MonoBehaviour
{
    void Awake() { transform.SetParent(null, false); DontDestroyOnLoad(gameObject); }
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
        var menu = SceneManager.GetActiveScene();
        // A scene of the build that is not loaded is invalid, so a script that tests IsValid() loads it.
        Log.notLoadedInvalid = !SceneManager.GetSceneByName("globalscene").IsValid();
        SceneManager.LoadScene("globalscene", LoadSceneMode.Additive);
        Log.loadedValid = SceneManager.GetSceneByName("globalscene").IsValid() && SceneManager.GetSceneByName("globalscene").isLoaded;
        // The load call returns with the scene in the tree, so it can be made active at once.
        SceneManager.activeSceneChanged += (o, n) => Log.activeEvents += o.name + ">" + n.name + ";";
        Log.addActiveSet = SceneManager.SetActiveScene(SceneManager.GetSceneByName("globalscene"));
        Log.addActiveName = SceneManager.GetActiveScene().name;
        Log.addActiveBack = SceneManager.SetActiveScene(menu) && SceneManager.GetActiveScene().name == menu.name;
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
        var source = ScriptableObject.CreateInstance<CloneData>();
        var copy = Instantiate(source);
        copy.names.Add("c");
        Log.cloneOk = copy != source && copy.count == 3 && copy.names.Count == 3 && source.names.Count == 2;
        var doomed = new GameObject("Doomed");
        yield return null;
        Destroy(doomed);
        var unload = SceneManager.UnloadSceneAsync("globalscene");
        Log.unloadPending = !unload.isDone;
        yield return unload;
        Log.unloadDone = unload.isDone && FindObjectOfType<GlobalMgr>() == null;
        var again = SceneManager.LoadSceneAsync("globalscene", LoadSceneMode.Additive);
        Log.asyncLoadPending = !again.isDone;
        yield return again;
        Log.asyncLoadDone = again.isDone && SceneManager.GetSceneByName("globalscene").IsValid();
        SceneManager.UnloadSceneAsync("globalscene");
        for (int i = 0; i < 4; i++) yield return null;
        Log.unloadedInvalid = !SceneManager.GetSceneByName("globalscene").IsValid();
        Log.destroyedIsNull = doomed == null && (object)doomed != null && !(doomed != null);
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
        // The colour belongs to the camera node (Camera2D.background_color), the project's clear colour is left alone.
        var node2 = ((Godot.SceneTree)Godot.Engine.GetMainLoop()).Root.GetViewport().GetCamera2D();
        Check("backgroundColor drives Camera2D.BackgroundColor", node2 != null && node2.BackgroundColor.R > 0.99f && node2.BackgroundColor.G < 0.01f);
        cam.clearFlags = CameraClearFlags.SolidColor;
        Check("clearFlags SolidColor sets Camera2D background mode Color", node2.BackgroundMode == Godot.Camera2D.BackgroundModeEnum.Color && cam.clearFlags == CameraClearFlags.SolidColor);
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

// Raycasts and overlap queries in a loop: the query objects must be released (a leak shows in the log at shutdown).
public class QueryProbe : MonoBehaviour
{
    System.Collections.IEnumerator Start()
    {
        int hits = 0;
        for (int frame = 0; frame < 5; frame++)
        {
            for (int i = 0; i < 40; i++)
            {
                Physics2D.Raycast(new Vector2(0, 0), Vector2.right, 10f);
                Physics2D.RaycastAll(new Vector2(0, 0), Vector2.up, 10f);
                Physics2D.OverlapCircle(new Vector2(1, 1), 1f);
                Physics2D.OverlapBoxAll(new Vector2(1, 1), new Vector2(1, 1), 0f);
                if (Physics.Raycast(Vector3.zero, Vector3.forward, 10f)) hits++;
                Physics.RaycastAll(Vector3.zero, Vector3.up, 10f);
                Physics.OverlapSphere(Vector3.zero, 1f);
            }
            yield return null;
        }
        Log.queriesRan = true;
        // A sliced sprite is a NinePatchRect; the component reads and sets its texture and size.
        var go = new GameObject("Patch");
        var np = new Godot.NinePatchRect();
        go.Node.AddChild(np);
        var sr = go.GetComponent<SpriteRenderer>();
        var tex = Godot.ImageTexture.CreateFromImage(Godot.Image.CreateEmpty(16, 16, false, Godot.Image.Format.Rgba8));
        if (sr != null)
        {
            sr.sprite = new Sprite { native = tex };
            sr.size = new Vector2(2, 1);
            Log.patchOk = sr.sprite != null && np.Texture == tex && Mathf.Abs(sr.size.x - 2f) < 0.01f && Mathf.Abs(sr.size.y - 1f) < 0.01f;
        }
    }
}

// Invoke can be cancelled by name; AddComponent(Type) and the GameObject constructor with types work.
public class InvokeProbe : MonoBehaviour
{
    int a, b;
    void A() { a++; }
    void B() { b++; }
    System.Collections.IEnumerator Start()
    {
        Invoke("A", 0.05f); Invoke("B", 0.05f);
        bool pending = IsInvoking("A") && IsInvoking();
        CancelInvoke("A");
        for (int i = 0; i < 20; i++) yield return null;
        yield return new WaitForSeconds(0.2f);
        Log.invokeOk = pending && a == 0 && b == 1 && !IsInvoking("B");
        var go = new GameObject("Typed", typeof(ClickCounter));
        Log.componentOk = go.GetComponent<ClickCounter>() != null && go.AddComponent(typeof(ClickCounter)) != null;
    }
}

// Quit order: OnApplicationQuit, then OnDisable, then OnDestroy, all while the objects are alive.
public class QuitProbe : MonoBehaviour
{
    void Awake() { DontDestroyOnLoad(gameObject); }
    void OnApplicationQuit() { Log.quitOrder += "quit," + (gameObject != null && gameObject.activeInHierarchy ? "alive," : "gone,"); }
    void OnDisable() { Log.quitOrder += "disable,"; }
    void OnDestroy() { Log.quitOrder += "destroy"; }
}

public class WaitForFlag : CustomYieldInstruction { public override bool keepWaiting => !Log.coCustomFlag; }

// Coroutine rules: a new coroutine's first wait ends in a later frame, custom waits, string based start and stop.
public class CoProbe : MonoBehaviour
{
    int ticks;
    void Awake() { DontDestroyOnLoad(gameObject); }
    void Start()
    {
        Log.coStart = Time.frameCount;
        StartCoroutine(Main());
        StartCoroutine("Named");
        Invoke("Later", 0.05f);
    }
    void Update() { if (++ticks == 6) Log.coCustomFlag = true; if (ticks == 8) StopCoroutine("Named"); }
    IEnumerator Main()
    {
        Log.coFirst = Time.frameCount;
        yield return null;
        Log.coSecond = Time.frameCount;
        yield return new WaitForFlag();
        Log.coCustom = Time.frameCount;
    }
    IEnumerator Named() { while (true) { Log.coNamed++; yield return null; } }
    void Later() { Log.coInvoked++; }
}

// Legacy mouse messages and screen visibility on a 2D collider.
public class MouseProbe : MonoBehaviour
{
    void Add(string n) { if (!Log.mouseLog.EndsWith(n + ",")) Log.mouseLog += n + ","; }
    void OnMouseEnter() { Add("enter"); }
    void OnMouseOver() { Add("over"); }
    void OnMouseDown() { Add("down"); }
    void OnMouseDrag() { Add("drag"); }
    void OnMouseUp() { Add("up"); }
    void OnMouseUpAsButton() { Add("button"); }
    void OnMouseExit() { Add("exit"); }
    void OnBecameVisible() { Log.visible++; }
    void OnBecameInvisible() { Log.invisible++; }
}
