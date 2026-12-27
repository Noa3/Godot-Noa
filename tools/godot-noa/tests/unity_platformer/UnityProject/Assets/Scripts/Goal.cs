using UnityEngine;

public class Goal : MonoBehaviour
{
    public GameManager manager;

    void OnTriggerEnter2D(Collider2D other)
    {
        if (other.CompareTag("Player")) { manager.won = true; Debug.Log("Level complete, score " + manager.score); }
    }
}
