using UnityEngine;

public class Coin : MonoBehaviour
{
    public int value = 1;
    public static int Collected;

    void OnTriggerEnter2D(Collider2D other)
    {
        if (!other.CompareTag("Player")) return;
        GameManager.Instance.AddScore(value);
        Collected++;
        Destroy(gameObject);
    }
}
