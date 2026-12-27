using UnityEngine;

// Uses an API the compatibility layer does not have: it must be reported and left out, the level still plays.
public class Fancy : MonoBehaviour
{
    void Start() { var area = Screen.safeArea; Debug.Log(area); }
}
