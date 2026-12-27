using UnityEngine;

public class Coin : MonoBehaviour
{
    public int value = 1;
    public Sprite icon;
    public AudioClip pickup;
    public static int Collected;
    public static int IconWidth;
    public static int IconSheetWidth;
    public static float PivotX;
    public static float ClipLength;

    void OnTriggerEnter2D(Collider2D other)
    {
        if (!other.CompareTag("Player")) return;
        GameManager.Instance.AddScore(value);
        Collected++;
        if (icon != null) { IconWidth = (int)(icon.size.x * icon.pixelsPerUnit); IconSheetWidth = icon.texture.width; PivotX = icon.pivot.x; }
        if (pickup != null) { ClipLength = pickup.length; AudioSource.PlayClipAtPoint(pickup, transform.position); }
        Destroy(gameObject);
    }
}
