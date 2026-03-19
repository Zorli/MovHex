#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

// Data model:
// - Each hex has a traversal cost in [0, 100]. Unspecified hexes default to cost 1.
// - Air routes are stored per-source-hex (max 5) and do not carry an extra cost: they use the source hex cost.
// - travel_cost uses Dijkstra with a binary min-heap and a side grid to support efficient decrease-key.

int is_initialized = 0;
int num_columns, num_rows;

typedef struct
{
    int row, col;
} Hex;

typedef struct
{
    Hex destination;
} AirRoute;

typedef struct Node
{
    Hex key;
    int cost;
    int route_count;
    AirRoute *routes; // routes use the source hex cost (no separate edge weight)
    struct Node *next; // pointer to the next node
} Node;

typedef struct
{
    Hex from;
    Hex to;
    int cost;
} TravelCostCacheEntry;

int cached_results_count = 0;
// Cache for travel_cost queries (max 100 entries).
// It is invalidated whenever costs or air routes change.
TravelCostCacheEntry cached_travel_costs[100];

#define HASH_SIZE 262144 // power of 2
Node *hash_table[HASH_SIZE];

// Computes the bucket index for a hex coordinate.
static inline int hash_index(Hex E)
{
    return ((E.row * num_columns) + E.col) & (HASH_SIZE - 1);
}

static inline void set_hex_cost(Hex E, int cost)
{
    int index = hash_index(E);
    Node *head = hash_table[index]; // bucket head
    // Clamp to the valid range, then update/insert the entry in the hash table.
    if (cost > 100)
    {
        cost = 100;
    }
    else if (cost < 0)
    {
        cost = 0;
    }
    while (head != NULL)
    {
        if (head->key.col == E.col && head->key.row == E.row)
        {
            head->cost = cost; // if found, update the cost and return
            return;
        }
        head = head->next;
    }
    // otherwise, insert the hex into the hashmap
    Node *new_node = malloc(sizeof(Node));
    new_node->cost = cost;
    new_node->key = E;
    new_node->next = hash_table[index];
    hash_table[index] = new_node; // insert the new node at the head of the list
    new_node->route_count = 0;
    new_node->routes = NULL;
}

static inline int get_hex_cost(Hex E)
{
    int result = 1; // default traversal cost for hexes not present in the hash table
    int index = hash_index(E);
    Node *head = hash_table[index];
    while (head != NULL)
    {
        if (head->key.col == E.col && head->key.row == E.row)
        {
            result = head->cost; // found: overwrite the result (keep scanning for safety)
        }
        head = head->next;
    }
    return result;
}

static inline void clear_hash_table()
{
    // iterate over all buckets in the table
    // and free every node in each bucket
    for (int i = 0; i < HASH_SIZE; i++)
    {
        Node *head = hash_table[i];
        while (head != NULL)
        {
            Node *x = head;
            head = head->next;
            if (x->routes != NULL)
            {
                free(x->routes);
            }
            free(x); // like removing the head repeatedly until the list is empty
        }
        hash_table[i] = NULL;
    }
}

// Min-heap item: coordinate + current tentative distance.
typedef struct
{
    Hex key;
    int distance;
} HeapItem;

// Side grid storing:
// - heap_index: current position in the heap (or -1 if not in heap)
// - cost: current tentative distance (or -1 if unvisited)
typedef struct
{
    int heap_index;
    int cost;
} GridCell;

HeapItem *heap_items;
GridCell *grid;

static inline void init(int columns, int rows)
{
    if (columns > 0 && rows > 0)
    {
        num_columns = columns;
        num_rows = rows;
        is_initialized = 1;
        heap_items = malloc((num_rows / 2) * num_columns * sizeof(HeapItem));
        grid = malloc(num_rows * num_columns * sizeof(GridCell));
        printf("OK\n");
    }
    else
    {
        printf("KO\n");
    }
}

static inline void reset_all()
{
    is_initialized = 0;
    clear_hash_table();
    free(heap_items);
    free(grid);
}

static inline void toggle_air_route(int x1, int y1, int x2, int y2)
{
    Hex e;
    e.col = x1;
    e.row = y1;
    int cost = get_hex_cost(e); // read the current cost and store it in the hash (even if unchanged)
    set_hex_cost(e, cost);
    int index = hash_index(e); // get the bucket index to access the node
    Node *z = hash_table[index];
    if (z->routes != NULL)
    {
        for (int i = 0; i < z->route_count; i++)
        {
            if (z->routes[i].destination.col == x2 && z->routes[i].destination.row == y2)
            {
                AirRoute temp = z->routes[z->route_count - 1];
                z->routes[z->route_count - 1] = z->routes[i];
                z->routes[i] = temp;
                z->route_count--;
                printf("OK\n");
                cached_results_count = 0; // invalidate travel_cost cache
                return;
            }
        }
        if (z->route_count < 5)
        {
            // append the route in the next slot
            AirRoute route;
            route.destination.col = x2;
            route.destination.row = y2;
            z->routes[z->route_count] = route;
            z->route_count++;
            printf("OK\n");
            cached_results_count = 0; // invalidate travel_cost cache
            return;
        }
        else
        {
            printf("KO\n");
            return;
        }
    }
    else
    {
        z->routes = malloc(5 * sizeof(AirRoute));
        AirRoute route;
        route.destination.col = x2;
        route.destination.row = y2;
        z->routes[z->route_count] = route;
        z->route_count++;
        printf("OK\n");
        cached_results_count = 0; // invalidate travel_cost cache
        return;
    }
}

static inline void change_cost(int x, int y, int delta, int radius) // air routes should be updated too
{
    if (x < 0 || x > num_columns - 1 || y < 0 || y > num_rows - 1)
    {
        printf("KO\n");
        return;
    }
    if (delta < -10 || delta > 10 || radius < 1)
    {
        printf("KO\n");
        return;
    }
    /*Coordinate recap
    starting from x (column) and y (row):
 
    if y is even:
    north-east __  row + 1, column
    north-west __  row + 1, column - 1
    east       __  row, column + 1
    west       __  row, column - 1
    south-east __  row - 1, column
    south-west __  row - 1, column - 1
 
    if y is odd:
    north-east __  row + 1, column + 1
    north-west __  row + 1, column
    east       __  row, column + 1
    west       __  row, column - 1
    south-east __  row - 1, column + 1
    south-west __  row - 1, column
    */
    Hex e;
    e.col = x;
    e.row = y;
    int c = get_hex_cost(e);
    c += delta;
    set_hex_cost(e, c);
    double radius_d = (double)radius;

    cached_results_count = 0; // invalidate travel_cost cache

    if (y % 2 == 0) // even row
    {
        for (int i = 1; i < radius; i++)
        {
            int delta_i = (int)floor(delta * (radius_d - i) / radius_d);
            // update east
            if (x + i < num_columns)
            {
                e.col = x + i;
                e.row = y;
                c = get_hex_cost(e);
                set_hex_cost(e, c + delta_i);
            }
            // update west
            if (x - i >= 0)
            {
                e.col = x - i;
                e.row = y;
                c = get_hex_cost(e);
                set_hex_cost(e, c + delta_i);
            }
            for (int j = 1; j < i; j++) // climb to the correct height
            {
                // left side: go up (north-east direction)
                if (x - i + j / 2 >= 0 && y + j < num_rows)
                {
                    e.col = x - i + j / 2;
                    e.row = y + j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
                // left side: go down (south-east direction); only the row changes
                if (x - i + j / 2 >= 0 && y - j >= 0)
                {
                    e.col = x - i + j / 2;
                    e.row = y - j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
                // right side: go up (north-west direction)
                if (x + i - (j + 1) / 2 < num_columns && y + j < num_rows)
                {
                    e.col = x + i - (j + 1) / 2;
                    e.row = y + j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
                // right side: go down; only the row changes
                if (x + i - (j + 1) / 2 < num_columns && y - j >= 0)
                {
                    e.col = x + i - (j + 1) / 2;
                    e.row = y - j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
            }
            for (int j = 0; j < (x + i / 2) - (x - (i + 1) / 2) + 1; j++) // fill the top/bottom edge
            {
                if (y + i < num_rows && x - (i + 1) / 2 + j >= 0 && x - (i + 1) / 2 + j < num_columns)
                {
                    e.row = y + i;
                    e.col = x - (i + 1) / 2 + j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
                if (y - i >= 0 && x - (i + 1) / 2 + j >= 0 && x - (i + 1) / 2 + j < num_columns)
                {
                    e.row = y - i;
                    e.col = x - (i + 1) / 2 + j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
            }
        }
    }
    else // odd row
    {
        for (int i = 1; i < radius; i++)
        {
            int delta_i = (int)floor(delta * (radius_d - i) / radius_d);
            // update east
            if (x + i < num_columns)
            {
                e.col = x + i;
                e.row = y;
                c = get_hex_cost(e);
                set_hex_cost(e, c + delta_i);
            }
            // update west
            if (x - i >= 0)
            {
                e.col = x - i;
                e.row = y;
                c = get_hex_cost(e);
                set_hex_cost(e, c + delta_i);
            }
            for (int j = 1; j < i; j++) // climb to the correct height
            {
                // left side: go up (north-east direction)
                if (x - i + (j + 1) / 2 >= 0 && y + j < num_rows)
                {
                    e.col = x - i + (j + 1) / 2;
                    e.row = y + j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
                // left side: go down; only the row changes
                if (x - i + (j + 1) / 2 >= 0 && y - j >= 0)
                {
                    e.col = x - i + (j + 1) / 2;
                    e.row = y - j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
                // right side: go up (north-west direction)
                if (x + i - j / 2 < num_columns && y + j < num_rows)
                {
                    e.col = x + i - j / 2;
                    e.row = y + j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
                // right side: go down; only the row changes
                if (x + i - j / 2 < num_columns && y - j >= 0)
                {
                    e.col = x + i - j / 2;
                    e.row = y - j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
            }
            for (int j = 0; j < (x + (i + 1) / 2) - (x - i / 2) + 1; j++) // fill the top/bottom edge
            {
                if (y + i < num_rows && x - (i / 2) + j >= 0 && x - (i / 2) + j < num_columns)
                {
                    e.row = y + i;
                    e.col = x - (i / 2) + j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
                if (y - i >= 0 && x - (i / 2) + j >= 0 && x - (i / 2) + j < num_columns)
                {
                    e.row = y - i;
                    e.col = x - (i / 2) + j;
                    c = get_hex_cost(e);
                    set_hex_cost(e, c + delta_i);
                }
            }
        }
    }
    printf("OK\n");
}

int heap_size = 0;

static inline void swap_items(HeapItem *from, HeapItem *to)
{
    HeapItem z = *from;
    *from = *to;
    *to = z;
}

static inline void heap_bubble_up(int item_index)
{
    while (item_index > 0)
    {
        int parent_index = (item_index - 1) / 2;
        if (heap_items[item_index].distance < heap_items[parent_index].distance)
        {
            int pos1 = (num_rows - 1 - heap_items[item_index].key.row) * num_columns + heap_items[item_index].key.col;     // e1 position in the grid
            int pos2 = (num_rows - 1 - heap_items[parent_index].key.row) * num_columns + heap_items[parent_index].key.col; // e2 position in the grid
            grid[pos1].heap_index = parent_index;                                                                          // keep grid heap_index in sync
            grid[pos2].heap_index = item_index;                                                                            // keep grid heap_index in sync
            swap_items(&heap_items[parent_index], &heap_items[item_index]);
            item_index = parent_index;
        }
        else
        {
            item_index = -1; // avoid a break by using the while boundary case
        }
    }
}
int www = 0;
static inline void heap_push(HeapItem z)
{
    heap_items[heap_size] = z;
    grid[(num_rows - 1 - z.key.row) * num_columns + z.key.col].heap_index = heap_size;
    grid[(num_rows - 1 - z.key.row) * num_columns + z.key.col].cost = z.distance;
    heap_bubble_up(heap_size);
    heap_size++;
}

static inline void heapify_down(int item_index)
{
    int right_index = 2 * item_index + 2;
    int left_index = 2 * item_index + 1;
    int smallest_index = item_index;
    if (heap_items[right_index].distance < heap_items[smallest_index].distance && right_index < heap_size)
    {
        smallest_index = right_index;
    }
    if (heap_items[left_index].distance < heap_items[smallest_index].distance && left_index < heap_size)
    {
        smallest_index = left_index;
    }
    if (item_index != smallest_index)
    {
        int pos1 = (num_rows - 1 - heap_items[item_index].key.row) * num_columns + heap_items[item_index].key.col;               // e1 position in the grid
        int pos2 = (num_rows - 1 - heap_items[smallest_index].key.row) * num_columns + heap_items[smallest_index].key.col;       // e2 position in the grid
        int c = grid[pos1].cost;
        grid[pos1].heap_index = smallest_index; // keep grid heap_index in sync
        grid[pos2].heap_index = item_index;     // keep grid heap_index in sync
        grid[pos1].cost = grid[pos2].cost;
        grid[pos2].cost = c;
        swap_items(&heap_items[item_index], &heap_items[smallest_index]);
        heapify_down(smallest_index);
    }
}

static inline HeapItem heap_pop()
{
    HeapItem min = heap_items[0];
    int pos = (num_rows - 1 - min.key.row) * num_columns + min.key.col;
    grid[pos].heap_index = -1;                                                                         // once popped from the heap, it no longer has a position
    heap_items[0] = heap_items[heap_size - 1];                                                         // move the last element to the top
    grid[(num_rows - 1 - heap_items[0].key.row) * num_columns + heap_items[0].key.col].heap_index = 0; // keep grid heap_index in sync
    heap_size--;
    heapify_down(0); // restore heap order from the root
    return min;
}
static inline void push_neighbors(HeapItem e)
{
    HeapItem p;
    int cost = get_hex_cost(e.key);
    if (cost != 0)
    {
        if (e.key.col - 1 >= 0)
        {
            p.key.col = e.key.col - 1;
            p.key.row = e.key.row;
            int costo2 = get_hex_cost(p.key);
            if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index != -1)
            {
                if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                {
                    p.distance = e.distance + costo2;
                    grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost = p.distance;
                    heap_bubble_up(grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index);
                }
            }
            else if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost == -1)
            {
                p.distance = e.distance + costo2;
                heap_push(p);
            }
            else if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
            {
                p.distance = e.distance + costo2;
                heap_push(p);
            }
        }
        if (e.key.col + 1 < num_columns)
        {
            p.key.col = e.key.col + 1;
            p.key.row = e.key.row;
            int costo2 = get_hex_cost(p.key);
            if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index != -1)
            {
                if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                {
                    p.distance = e.distance + costo2;
                    grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost = p.distance;
                    heap_bubble_up(grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index);
                }
            }
            else if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost == -1)
            {
                p.distance = e.distance + costo2;
                heap_push(p);
            }
            else if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
            {
                p.distance = e.distance + costo2;
                heap_push(p);
            }
        }
        if (e.key.row % 2 == 0)
        {
            // north-east
            if (e.key.row + 1 < num_rows)
            {
                p.key.col = e.key.col;
                p.key.row = e.key.row + 1;
                int costo2 = get_hex_cost(p.key);
                if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index != -1)
                {
                    if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                    {
                        p.distance = e.distance + costo2;
                        grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost = p.distance;
                        heap_bubble_up(grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index);
                    }
                }
                else if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost == -1)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
                else if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
            }
            // north-west
            if (e.key.col - 1 >= 0 && e.key.row + 1 < num_rows)
            {
                p.key.col = e.key.col - 1;
                p.key.row = e.key.row + 1;
                int costo2 = get_hex_cost(p.key);
                if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index != -1)
                {
                    if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                    {
                        p.distance = e.distance + costo2;
                        grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost = p.distance;
                        heap_bubble_up(grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index);
                    }
                }
                else if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost == -1)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
                else if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
            }
            // south-west
            if (e.key.col - 1 >= 0 && e.key.row - 1 >= 0)
            {
                p.key.col = e.key.col - 1;
                p.key.row = e.key.row - 1;
                int costo2 = get_hex_cost(p.key);
                if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index != -1)
                {
                    if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                    {
                        p.distance = e.distance + costo2;
                        grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost = p.distance;
                        heap_bubble_up(grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index);
                    }
                }
                else if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost == -1)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
                else if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
            }
            // south-east
            if (e.key.row - 1 >= 0)
            {
                p.key.col = e.key.col;
                p.key.row = e.key.row - 1;
                int costo2 = get_hex_cost(p.key);
                if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index != -1)
                {
                    if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                    {
                        p.distance = e.distance + costo2;
                        grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost = p.distance;
                        heap_bubble_up(grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index);
                    }
                }
                else if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost == -1)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
                else if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
            }
        }
        else
        {
            // north-east
            if (e.key.row + 1 < num_rows && e.key.col + 1 < num_columns)
            {
                p.key.col = e.key.col + 1;
                p.key.row = e.key.row + 1;
                int costo2 = get_hex_cost(p.key);
                if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index != -1)
                {
                    if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                    {
                        p.distance = e.distance + costo2;
                        grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost = p.distance;
                        heap_bubble_up(grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index);
                    }
                }
                else if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost == -1)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
                else if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
            }
            // north-west
            if (e.key.row + 1 < num_rows)
            {
                p.key.col = e.key.col;
                p.key.row = e.key.row + 1;
                int costo2 = get_hex_cost(p.key);
                if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index != -1)
                {
                    if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                    {
                        p.distance = e.distance + costo2;
                        grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost = p.distance;
                        heap_bubble_up(grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index);
                    }
                }
                else if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost == -1)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
                else if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
            }
            // south-west
            if (e.key.row - 1 >= 0)
            {
                p.key.col = e.key.col;
                p.key.row = e.key.row - 1;
                int costo2 = get_hex_cost(p.key);
                if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index != -1)
                {
                    if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                    {
                        p.distance = e.distance + costo2;
                        grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost = p.distance;
                        heap_bubble_up(grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index);
                    }
                }
                else if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost == -1)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
                else if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
            }
            // south-east
            if (e.key.row - 1 >= 0 && e.key.col + 1 < num_columns)
            {
                p.key.col = e.key.col + 1;
                p.key.row = e.key.row - 1;
                int costo2 = get_hex_cost(p.key);
                if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index != -1)
                {
                    if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                    {
                        p.distance = e.distance + costo2;
                        grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost = p.distance;
                        heap_bubble_up(grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index);
                    }
                }
                else if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost == -1)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
                else if (e.distance + costo2 < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                {
                    p.distance = e.distance + costo2;
                    heap_push(p);
                }
            }
        }
        int index = hash_index(e.key);
        Node *z = hash_table[index];
        while (z != NULL)
        {
            if (z->key.col == e.key.col && z->key.row == e.key.row)
            {
                for (int i = 0; i < z->route_count; i++)
                {
                    p.key.row = z->routes[i].destination.row;
                    p.key.col = z->routes[i].destination.col;
                    if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index != -1)
                    {
                        if (e.distance + get_hex_cost(p.key) < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                        {
                            p.distance = e.distance + get_hex_cost(p.key);
                            grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost = p.distance;
                            heap_bubble_up(grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].heap_index);
                        }
                    }
                    else if (grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost == -1)
                    {
                        p.distance = e.distance + get_hex_cost(p.key);
                        heap_push(p);
                    }
                    else if (e.distance + get_hex_cost(p.key) < grid[(num_rows - 1 - p.key.row) * num_columns + p.key.col].cost)
                    {
                        p.distance = e.distance + get_hex_cost(p.key);
                        heap_push(p);
                    }
                }
                return;
            }
            z = z->next;
        }
    }
}

static inline void travel_cost(int x1, int y1, int x2, int y2)
{
    Hex start;
    start.col = x1;
    start.row = y1;
    if (get_hex_cost(start) != 0)
    {
        for (int i = 0; i < num_rows * num_columns; i++)
        {
            grid[i].heap_index = -1; // heap position unknown initially
            grid[i].cost = -1;
        }
        heap_size = 0;
        HeapItem current;
        current.key = start;
        current.distance = get_hex_cost(start);
        heap_push(current);
        while (grid[(num_rows - 1 - y2) * num_columns + x2].cost == -1 && heap_size != 0)
        {
            current = heap_pop();
            push_neighbors(current);
        }
        if (grid[(num_rows - 1 - y2) * num_columns + x2].cost != -1)
        {
            Hex target;
            target.col = x2;
            target.row = y2;
            printf("%d\n", heap_items[grid[(num_rows - 1 - y2) * num_columns + x2].heap_index].distance - get_hex_cost(target));
            cached_travel_costs[cached_results_count].cost = heap_items[grid[(num_rows - 1 - y2) * num_columns + x2].heap_index].distance - get_hex_cost(target);
            cached_travel_costs[cached_results_count].from.col = x1;
            cached_travel_costs[cached_results_count].from.row = y1;
            cached_travel_costs[cached_results_count].to.col = x2;
            cached_travel_costs[cached_results_count].to.row = y2;
            cached_results_count++;
        }
        else
        {
            printf("-1\n");
        }
        heap_size = 0;
    }
    else
    {
        printf("-1\n");
    }
}

int main()
{
    char line[50];
    char command[25];
    int x1, y1, x2, y2;
    while (fgets(line, sizeof(line), stdin) != NULL)
    {
        int x = sscanf(line, "%s %d %d %d %d", command, &x1, &y1, &x2, &y2);

        if (strcmp(command, "travel_cost") == 0)
        {
            if (x == 5)
            {
                if (is_initialized == 1 && x1 < num_columns && x1 >= 0 && y1 >= 0 && y1 < num_rows && x2 < num_columns && x2 >= 0 && y2 >= 0 && y2 < num_rows)
                {
                    if (x1 == x2 && y1 == y2)
                    {
                        printf("0\n");
                    }
                    else
                    {
                        int found = 0;
                        for (int i = 0; i < cached_results_count && found == 0; i++)
                        {
                            if (cached_travel_costs[i].from.col == x1 && cached_travel_costs[i].from.row == y1)
                            {
                                if (cached_travel_costs[i].to.col == x2 && cached_travel_costs[i].to.row == y2)
                                {
                                    found = 1;
                                    printf("%d\n", cached_travel_costs[i].cost);
                                }
                            }
                        }
                        if (found == 0)
                        {
                            travel_cost(x1, y1, x2, y2);
                        }
                    }
                }
                else
                {
                    printf("-1\n");
                }
            }
        }
        else if (strcmp(command, "change_cost") == 0)
        {
            if (x == 5)
            {
                if (is_initialized == 1)
                {
                    change_cost(x1, y1, x2, y2);
                }
                else
                {
                    printf("KO\n");
                }
            }
        }
        else if (strcmp(command, "toggle_air_route") == 0)
        {
            if (x == 5)
            {
                if (is_initialized == 1 && x1 >= 0 && x1 < num_columns && x2 >= 0 && x2 < num_columns && y1 >= 0 && y1 < num_rows && y2 >= 0 && y2 < num_rows && (x1 != x2 || y1 != y2))
                {
                    toggle_air_route(x1, y1, x2, y2);
                }
                else
                {
                    printf("KO\n");
                }
            }
        }
        else if (strcmp(command, "init") == 0)
        {
            if (x == 3)
            {
                if (is_initialized == 1)
                {
                    reset_all();
                }
                init(x1, y1);
                cached_results_count = 0;
            }
        }
    }
    reset_all();
}
