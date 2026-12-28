using UnityEngine;

// A platform that moves by Translate in world space, like many Unity samples do.
public class Lift : MonoBehaviour
{
    public float speed = 1f;
    public float top = 3f;
    float dir = 1f;
    public float highest;
    void Update()
    {
        transform.Translate(Vector3.up * dir * speed * Time.deltaTime, Space.World);
        if (transform.position.y > top) dir = -1f;
        if (transform.position.y < 0.2f) dir = 1f;
        highest = Mathf.Max(highest, transform.position.y);
    }
}
