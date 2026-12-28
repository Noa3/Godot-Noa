using UnityEngine;
using UnityEngine.UI;

// Score keeping; spawns one more coin from a prefab to show Instantiate.
public class GameManager : MonoBehaviour
{
    public static GameManager Instance;
    public GameObject coinPrefab;
    public GameObject player;
    public Text scoreText;
    public int score;
    public int lives = 3;
    public bool won;
    public static bool CheatsRan;
    public static int AwakeOrder;
    public int awakeIndex;

    void Awake()
    {
        Instance = this;
        awakeIndex = ++AwakeOrder;
    }

    void Start()
    {
        // Instantiate runs the new coin's Awake immediately, so its value can be changed right away.
        var coin = Instantiate(coinPrefab, new Vector3(-6f, 1f, 0f), Quaternion.identity);
        coin.GetComponent<Coin>().value = 10;
        Debug.Log("GameManager started, extra coin spawned at " + coin.transform.position);
    }

    public void AddScore(int n) { score += n; if (scoreText != null) scoreText.text = "Score: " + score; Debug.Log("score " + score); }
    public void PlayerHit()
    {
        lives--;
        Debug.Log("player hit at " + player.transform.position + ", lives " + lives);
        player.transform.position = new Vector3(0f, 1f, 0f);
        player.GetComponent<Rigidbody2D>().velocity = Vector2.zero;
    }
}
