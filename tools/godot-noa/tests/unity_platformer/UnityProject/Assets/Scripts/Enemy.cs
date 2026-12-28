using UnityEngine;

public class Enemy : MonoBehaviour
{
    public float speed = 1.5f;
    public float range = 1.5f;
    float startX;
    int dir = 1;
    Rigidbody2D rb;

    void Start() { startX = transform.position.x; rb = GetComponent<Rigidbody2D>(); }

    void Update()
    {
        if (transform.position.x > startX + range) dir = -1;
        if (transform.position.x < startX - range) dir = 1;
        rb.velocity = new Vector2(dir * speed, rb.velocity.y);
    }
}
