using UnityEngine;

// A game that saves its settings when it is switched off or closed, without calling PlayerPrefs.Save().
public class PrefsOnDestroy : MonoBehaviour
{
    void Awake() { Debug.Log("SCRIPT Awake ran"); }
    void OnDestroy() { Debug.Log("SCRIPT OnDestroy ran"); PlayerPrefs.SetInt("on_destroy", 11); PlayerPrefs.SetString("on_destroy_text", "bye"); }
}

public class PrefsOnDisable : MonoBehaviour
{
    void OnDisable() { Debug.Log("SCRIPT OnDisable ran"); PlayerPrefs.SetInt("on_disable", 12); }
}

// Unity sends OnApplicationQuit before OnDisable and OnDestroy, while every object is still alive.
public class PrefsOnApplicationQuit : MonoBehaviour
{
    void OnApplicationQuit() { Debug.Log("SCRIPT OnApplicationQuit ran"); PlayerPrefs.SetInt("on_quit", 13); }
}
