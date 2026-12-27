using UnityEngine;

public class Pickup : MonoBehaviour
{
    public int value = 1;
    public float spin = 90f;
    void Update() { transform.Rotate(0f, spin * Time.deltaTime, 0f); }
}
