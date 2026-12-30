using UnityEngine;
using UnityEngine.SceneManagement;

public class MenuController : MonoBehaviour
{
    public static MenuController Instance;
    public string levelScene = "Level";
    public static int LoadedEvents;
    void Awake() { Instance = this; SceneManager.sceneLoaded += (s, m) => { if (s.name == "Level") LoadedEvents++; }; }
    public static int Quality = -1;
    public static int RowClicks;
    public void RowClicked() { RowClicks++; }
    public void SetQuality(int level) { Quality = level; }
    public void StartGame() { Debug.Log("Menu: loading " + levelScene); SceneManager.LoadScene(levelScene); }
}
