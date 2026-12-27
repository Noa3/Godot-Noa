using UnityEngine;

// Disabled in the scene: Update must never run.
public class Cheats : MonoBehaviour
{
    void Update() { GameManager.CheatsRan = true; }
}
