using UnityEngine;

public class Goal : MonoBehaviour
{
    public GameManager manager;
    public LevelSettings settings;

    void OnTriggerEnter2D(Collider2D other)
    {
        if (other.CompareTag("Player")) { manager.AddScore(settings.goalBonus); manager.won = true; Debug.Log("Level complete, score " + manager.score); }
    }
}
