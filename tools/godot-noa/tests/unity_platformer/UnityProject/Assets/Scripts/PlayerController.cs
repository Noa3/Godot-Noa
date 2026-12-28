using UnityEngine;

public class PlayerController : MonoBehaviour
{
    public float speed = 5f;
    public float jumpForce = 8f;
    public GameManager manager;
    public Transform groundCheck;
    public LayerMask groundMask = ~0;
    public bool grounded;
    public int stomps;

    Rigidbody2D rb;

    void Awake() { rb = GetComponent<Rigidbody2D>(); }

    void Update()
    {
        float h = Input.GetAxisRaw("Horizontal");
        rb.velocity = new Vector2(h * speed, rb.velocity.y);
        var hit = Physics2D.Raycast(groundCheck.position, Vector2.down, 0.15f, groundMask);
        grounded = hit.collider != null;
        if (Input.GetKeyDown(KeyCode.Space) && grounded)
            rb.velocity = new Vector2(rb.velocity.x, jumpForce);
    }

    void OnCollisionEnter2D(Collision2D c)
    {
        if (!c.gameObject.CompareTag("Enemy")) return;
        if (transform.position.y > c.transform.position.y + 0.5f)
        {
            Destroy(c.gameObject);
            stomps++;
            rb.velocity = new Vector2(rb.velocity.x, jumpForce * 0.6f);
            manager.AddScore(100);
        }
        else manager.PlayerHit();
    }
}
