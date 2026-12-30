using UnityEngine;

public class GameManager3D : MonoBehaviour
{
    public static GameManager3D Instance;
    public int score;
    public int hits;
    public bool bonusReady;
    void Awake() { Instance = this; }
    void Start() { StartCoroutine(Bonus()); }
    System.Collections.IEnumerator Bonus() { yield return new WaitForSeconds(0.5f); bonusReady = true; }
    public void AddScore(int v) { score += v; }
    public void Hit() { hits++; }
}
