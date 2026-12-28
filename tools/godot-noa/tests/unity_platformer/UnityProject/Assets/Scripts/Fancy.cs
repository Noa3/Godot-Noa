using UnityEngine;

// Uses an API the compatibility layer does not have: the build script disables that statement, reports it, and the level still plays.
public class Fancy : MonoBehaviour
{
    void Start() { var area = Screen.safeArea; Debug.Log(area); }
}
