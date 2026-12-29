using System;
using UnityEngine;
using UnityEngine.SceneManagement;

// Scripts that do what real third-party packages do in Awake and OnEnable while a scene is still being built.
public static class Log
{
    public static int enabledCount, awakeCount, throwerNormalAwake, persistTicks, cloneCount, afterSurvivor;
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
