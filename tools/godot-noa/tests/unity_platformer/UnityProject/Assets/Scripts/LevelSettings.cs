using UnityEngine;

[CreateAssetMenu(menuName = "Platformer/Level Settings")]
public class LevelSettings : ScriptableObject
{
    public string title;
    public int goalBonus = 1;
    public Sprite coinIcon;
    public AudioClip pickupSound;
}
