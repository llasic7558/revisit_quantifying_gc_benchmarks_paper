#include "h2.h"

/* ── Node allocation ──────────────────────────────────────────────── */

static BTreeNode *node_create(int is_leaf)
{
    BTreeNode *n = (BTreeNode *)TRACKED_CALLOC(1, sizeof(BTreeNode));
    n->is_leaf = is_leaf;
    n->num_keys = 0;
    n->next = NULL;
    return n;
}

/* ── Create / Destroy ─────────────────────────────────────────────── */

BTree *btree_create(void)
{
    BTree *t = (BTree *)TRACKED_MALLOC(sizeof(BTree));
    t->root = node_create(1);
    t->size = 0;
    return t;
}

static void node_destroy(BTreeNode *n)
{
    if (!n) return;
    if (!n->is_leaf) {
        for (int i = 0; i <= n->num_keys; i++)
            node_destroy(n->children[i]);
    }
    TRACKED_FREE(n);
}

void btree_destroy(BTree *tree)
{
    if (!tree) return;
    node_destroy(tree->root);
    TRACKED_FREE(tree);
}

/* ── Lookup ───────────────────────────────────────────────────────── */

void *btree_lookup(BTree *tree, uint64_t key)
{
    BTreeNode *n = tree->root;
    while (n) {
        int i = 0;
        while (i < n->num_keys && key > n->keys[i]) i++;
        if (n->is_leaf) {
            if (i < n->num_keys && key == n->keys[i])
                return n->values[i];
            return NULL;
        }
        if (i < n->num_keys && key == n->keys[i])
            n = n->children[i + 1];
        else
            n = n->children[i];
    }
    return NULL;
}

/* ── Split child ──────────────────────────────────────────────────── */

static void split_child(BTreeNode *parent, int idx, BTreeNode *child)
{
    int mid = BTREE_MAX_KEYS / 2;
    BTreeNode *right = node_create(child->is_leaf);

    if (child->is_leaf) {
        right->num_keys = child->num_keys - mid;
        for (int i = 0; i < right->num_keys; i++) {
            right->keys[i] = child->keys[mid + i];
            right->values[i] = child->values[mid + i];
        }
        child->num_keys = mid;
        right->next = child->next;
        child->next = right;
        uint64_t promote_key = right->keys[0];
        for (int i = parent->num_keys; i > idx; i--) {
            parent->keys[i] = parent->keys[i - 1];
            parent->children[i + 1] = parent->children[i];
        }
        parent->keys[idx] = promote_key;
        parent->children[idx + 1] = right;
        parent->num_keys++;
    } else {
        right->num_keys = child->num_keys - mid - 1;
        for (int i = 0; i < right->num_keys; i++) {
            right->keys[i] = child->keys[mid + 1 + i];
            right->children[i] = child->children[mid + 1 + i];
        }
        right->children[right->num_keys] = child->children[child->num_keys];
        uint64_t promote_key = child->keys[mid];
        child->num_keys = mid;
        for (int i = parent->num_keys; i > idx; i--) {
            parent->keys[i] = parent->keys[i - 1];
            parent->children[i + 1] = parent->children[i];
        }
        parent->keys[idx] = promote_key;
        parent->children[idx + 1] = right;
        parent->num_keys++;
    }
}

/* ── Insert ───────────────────────────────────────────────────────── */

static int insert_nonfull(BTreeNode *n, uint64_t key, void *value, int *is_new)
{
    if (n->is_leaf) {
        int i = n->num_keys - 1;
        /* Check for duplicate */
        for (int j = 0; j <= i; j++) {
            if (n->keys[j] == key) {
                n->values[j] = value;
                *is_new = 0;
                return 0;
            }
        }
        while (i >= 0 && key < n->keys[i]) {
            n->keys[i + 1] = n->keys[i];
            n->values[i + 1] = n->values[i];
            i--;
        }
        n->keys[i + 1] = key;
        n->values[i + 1] = value;
        n->num_keys++;
        *is_new = 1;
        return 0;
    }

    int i = n->num_keys - 1;
    while (i >= 0 && key < n->keys[i]) i--;
    i++;
    if (n->children[i]->num_keys == BTREE_MAX_KEYS) {
        split_child(n, i, n->children[i]);
        if (key > n->keys[i]) i++;
        else if (key == n->keys[i]) i++;
    }
    return insert_nonfull(n->children[i], key, value, is_new);
}

int btree_insert(BTree *tree, uint64_t key, void *value)
{
    BTreeNode *root = tree->root;
    if (root->num_keys == BTREE_MAX_KEYS) {
        BTreeNode *new_root = node_create(0);
        new_root->children[0] = root;
        split_child(new_root, 0, root);
        tree->root = new_root;
    }
    int is_new = 0;
    insert_nonfull(tree->root, key, value, &is_new);
    if (is_new) tree->size++;
    return is_new;
}

/* ── Delete ───────────────────────────────────────────────────────── */

int btree_delete(BTree *tree, uint64_t key)
{
    BTreeNode *n = tree->root;
    while (!n->is_leaf) {
        int i = 0;
        while (i < n->num_keys && key > n->keys[i]) i++;
        if (i < n->num_keys && key == n->keys[i]) i++;
        n = n->children[i];
    }
    for (int i = 0; i < n->num_keys; i++) {
        if (n->keys[i] == key) {
            for (int j = i; j < n->num_keys - 1; j++) {
                n->keys[j] = n->keys[j + 1];
                n->values[j] = n->values[j + 1];
            }
            n->num_keys--;
            tree->size--;
            return 1;
        }
    }
    return 0;
}

/* ── Min ──────────────────────────────────────────────────────────── */

void *btree_min(BTree *tree)
{
    if (!tree->root || tree->size == 0) return NULL;
    BTreeNode *n = tree->root;
    while (!n->is_leaf) n = n->children[0];
    if (n->num_keys == 0) return NULL;
    return n->values[0];
}

uint64_t btree_min_key(BTree *tree)
{
    BTreeNode *n = tree->root;
    while (!n->is_leaf) n = n->children[0];
    return n->keys[0];
}

/* ── Range Scan ───────────────────────────────────────────────────── */

int btree_range_scan(BTree *tree, uint64_t lo, uint64_t hi, btree_scan_fn fn, void *ctx)
{
    if (!tree->root || tree->size == 0) return 0;
    BTreeNode *n = tree->root;
    while (!n->is_leaf) {
        int i = 0;
        while (i < n->num_keys && lo > n->keys[i]) i++;
        n = n->children[i];
    }
    int count = 0;
    while (n) {
        for (int i = 0; i < n->num_keys; i++) {
            if (n->keys[i] > hi) return count;
            if (n->keys[i] >= lo) {
                if (fn(n->keys[i], n->values[i], ctx) != 0)
                    return count;
                count++;
            }
        }
        n = n->next;
    }
    return count;
}
