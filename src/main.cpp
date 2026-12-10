#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>
#include <allegro5/allegro_audio.h>
#include <allegro5/allegro_acodec.h>
#include <allegro5/allegro_font.h>

struct GridPosition {
    int row;
    int col;
};

// Pixel positions drive rendering and contact checks
struct PixelPosition {
    float x = 0.0f;
    float y = 0.0f;
};

struct TileMotion {
    PixelPosition pixel;
    PixelPosition frameStart;
    GridPosition destination{0, 0};
    bool moving = false;
};

PixelPosition TileCenter(GridPosition tile, float tileSize)
{
    return {(tile.col + 0.5f) * tileSize,
            (tile.row + 0.5f) * tileSize};
}

void ResetMotion(TileMotion& motion, GridPosition tile, float tileSize)
{
    motion.pixel = TileCenter(tile, tileSize);
    motion.frameStart = motion.pixel;
    motion.destination = tile;
    motion.moving = false;
}

void BeginMove(TileMotion& motion, GridPosition destination)
{
    motion.destination = destination;
    motion.moving = true;
}

// Returns true only on arrival
bool AdvanceMotion(TileMotion& motion, GridPosition& tile,
                   float pixelsPerTick, float tileSize)
{
    if (!motion.moving || pixelsPerTick <= 0.0f) return false;
    const PixelPosition target = TileCenter(motion.destination, tileSize);
    const float dx = target.x - motion.pixel.x;
    const float dy = target.y - motion.pixel.y;
    const float distance = std::sqrt(dx * dx + dy * dy);
    if (distance <= pixelsPerTick + 0.0001f) {
        motion.pixel = target;
        tile = motion.destination;
        motion.moving = false;
        return true;
    }
    motion.pixel.x += dx / distance * pixelsPerTick;
    motion.pixel.y += dy / distance * pixelsPerTick;
    return false;
}

bool MotionTouches(const TileMotion& a, const TileMotion& b,
                   float combinedRadius, bool swept)
{
    const float ex = a.pixel.x - b.pixel.x;
    const float ey = a.pixel.y - b.pixel.y;
    if (!swept) return ex * ex + ey * ey <= combinedRadius * combinedRadius;
    const float sx = a.frameStart.x - b.frameStart.x;
    const float sy = a.frameStart.y - b.frameStart.y;
    const float vx = ex - sx;
    const float vy = ey - sy;
    const float lengthSquared = vx * vx + vy * vy;
    const float t = lengthSquared > 0.0f
        ? std::clamp(-(sx * vx + sy * vy) / lengthSquared, 0.0f, 1.0f)
        : 0.0f;
    const float x = sx + vx * t;
    const float y = sy + vy * t;
    return x * x + y * y <= combinedRadius * combinedRadius;
}

enum class Direction
{
    None,
    Up,
    Down,
    Left,
    Right
};

enum class GameState
{
    Start,
    Playing,
    Won,
    GameOver
};

// Return the neighboring tile in the given direction
GridPosition GetNextPosition(
    GridPosition position,
    Direction direction)
{
    switch (direction)
    {
        case Direction::Up:
            --position.row;
            break;

        case Direction::Down:
            ++position.row;
            break;

        case Direction::Left:
            --position.col;
            break;

        case Direction::Right:
            ++position.col;
            break;

        case Direction::None:
            break;
    }

    return position;
}

// Check boundaries before accessing the destination tile
bool CanMove(
    const std::vector<std::string>& maze,
    GridPosition position,
    Direction direction)
{
    if (direction == Direction::None)
    {
        return false;
    }

    const GridPosition next =
        GetNextPosition(position, direction);

    if (next.row < 0 ||
        next.row >= static_cast<int>(maze.size()))
    {
        return false;
    }

    if (next.col < 0 ||
        next.col >= static_cast<int>(maze[next.row].size()))
    {
        return false;
    }

    return maze[next.row][next.col] != '#';
}

enum class GhostPersonality {
    Red,
    Pink,
    Cyan,
    Orange
};

struct Ghost {
    GridPosition spawnPosition;
    GridPosition position;
    GridPosition previousPosition;
    ALLEGRO_COLOR color;
    GhostPersonality personality;
    int movementCooldown = 0;
    int respawnTicks = 0;
    TileMotion motion{};
};

int manhattanDistance(GridPosition a, GridPosition b) {
    return std::abs(a.row - b.row) + std::abs(a.col - b.col);
}

GridPosition getGhostTarget(
    const Ghost& ghost,
    GridPosition playerPosition,
    GridPosition playerDirection
) {
    if (ghost.personality == GhostPersonality::Pink) {
        // Aim 4 tiles ahead of Pacman's current facing direction
        return {
            playerPosition.row + playerDirection.row * 4,
            playerPosition.col + playerDirection.col * 4
        };
    }

    // Red targets Pacman's exact tile
    return playerPosition;
}

GridPosition getExtendedGhostTarget(
    const Ghost& ghost,
    const Ghost& redGhost,
    GridPosition playerPosition,
    GridPosition playerDirection,
    int mazeRows
) {
    if (ghost.personality == GhostPersonality::Cyan) {
        // Pivot 2 tiles ahead of Pacman, then reflect it through the red ghost:
        // the target is the red-to-pivot line, doubled in length
        const int pivotRow = playerPosition.row + playerDirection.row * 2;
        const int pivotCol = playerPosition.col + playerDirection.col * 2;

        return {
            pivotRow + (pivotRow - redGhost.position.row),
            pivotCol + (pivotCol - redGhost.position.col)
        };
    }

    if (ghost.personality == GhostPersonality::Orange) {
        // Chase from far away; retreat to the bottom-left corner within 8 tiles
        const int dRow = playerPosition.row - ghost.position.row;
        const int dCol = playerPosition.col - ghost.position.col;

        if (dRow * dRow + dCol * dCol > 8 * 8) {
            return playerPosition;
        }
        return {mazeRows - 2, 1};
    }

    return getGhostTarget(ghost, playerPosition, playerDirection);
}

void DrawSword(float x, float y, float size)
{
    const float s = size / 32.0f;

    const ALLEGRO_COLOR silver = al_map_rgb(190, 210, 235);
    const ALLEGRO_COLOR highlight = al_map_rgb(245, 250, 255);
    const ALLEGRO_COLOR gold = al_map_rgb(230, 180, 50);
    const ALLEGRO_COLOR leather = al_map_rgb(125, 65, 35);

    // Handle
    al_draw_filled_rectangle(
        x - 2.0f*s, y + 4.0f*s,
        x + 2.0f*s, y + 11.0f*s,
        leather
    );

    // Blade shaft
    al_draw_filled_rectangle(
        x - 3.0f*s, y - 9.0f*s,
        x + 3.0f*s, y + 3.0f*s,
        silver
    );

    // Blade tip
    al_draw_filled_triangle(
        x - 3.0f*s, y - 9.0f*s,
        x + 3.0f*s, y - 9.0f*s,
        x,          y - 14.0f*s,
        silver
    );

    al_draw_filled_rectangle(
        x - 0.8f*s, y - 9.0f*s,
        x + 0.8f*s, y + 2.0f*s,
        highlight
    );

    // Crossguard
    al_draw_filled_rectangle(
        x - 7.0f*s, y + 2.0f*s,
        x + 7.0f*s, y + 5.0f*s,
        gold
    );

    // Pommel
    al_draw_filled_circle(
        x, y + 12.0f*s, 2.5f*s,
        gold
    );
}

void DrawKnight(float x, float y, float size, bool powered)
{
    const float s = size / 32.0f;

    // Cape
    al_draw_filled_triangle(
        x, y - 6*s,
        x - 11*s, y + 12*s,
        x + 10*s, y + 12*s,
        al_map_rgb(155, 35, 45)
    );

    // Boots
    al_draw_filled_rectangle(
        x - 6*s, y + 7*s,
        x - 1*s, y + 13*s,
        al_map_rgb(65, 65, 80)
    );

    al_draw_filled_rectangle(
        x + 1*s, y + 7*s,
        x + 6*s, y + 13*s,
        al_map_rgb(65, 65, 80)
    );

    // Chest armor
    al_draw_filled_rectangle(
        x - 7*s, y - 2*s,
        x + 7*s, y + 8*s,
        al_map_rgb(155, 170, 195)
    );

    // Helmet
    al_draw_filled_rectangle(
        x - 7*s, y - 12*s,
        x + 7*s, y - 1*s,
        al_map_rgb(205, 215, 230)
    );

    // Visor
    al_draw_filled_rectangle(
        x - 5*s, y - 8*s,
        x + 5*s, y - 5*s,
        al_map_rgb(30, 35, 50)
    );

    // Shield
    al_draw_filled_rectangle(
        x - 12*s, y,
        x - 6*s, y + 7*s,
        al_map_rgb(45, 90, 180)
    );

    al_draw_filled_triangle(
        x - 12*s, y + 7*s,
        x - 6*s, y + 7*s,
        x - 9*s, y + 11*s,
        al_map_rgb(45, 90, 180)
    );

    // Visible sword while powered
    if (powered)
    {
        DrawSword(x + 10*s, y, size * 0.65f);
    }
}

void DrawMonster(
    float x,
    float y,
    float size,
    ALLEGRO_COLOR color,
    bool frightened)
{
    const float s = size / 32.0f;

    // Horns
    al_draw_filled_triangle(
        x - 10*s, y - 4*s,
        x - 12*s, y - 13*s,
        x - 3*s, y - 8*s,
        al_map_rgb(235, 220, 175)
    );

    al_draw_filled_triangle(
        x + 10*s, y - 4*s,
        x + 12*s, y - 13*s,
        x + 3*s, y - 8*s,
        al_map_rgb(235, 220, 175)
    );

    // Head and body
    al_draw_filled_circle(x, y, 11*s, color);

    // Feet
    al_draw_filled_rectangle(
        x - 9*s, y + 6*s,
        x - 3*s, y + 12*s,
        color
    );

    al_draw_filled_rectangle(
        x + 3*s, y + 6*s,
        x + 9*s, y + 12*s,
        color
    );

    // Eyes
    al_draw_filled_circle(
        x - 4*s, y - 3*s, 3*s,
        al_map_rgb(255, 255, 255)
    );

    al_draw_filled_circle(
        x + 4*s, y - 3*s, 3*s,
        al_map_rgb(255, 255, 255)
    );

    al_draw_filled_circle(
        x - 4*s, y - 3*s, 1.3f*s,
        al_map_rgb(20, 20, 30)
    );

    al_draw_filled_circle(
        x + 4*s, y - 3*s, 1.3f*s,
        al_map_rgb(20, 20, 30)
    );

    if (frightened)
    {
        // Open mouth while fleeing
        al_draw_filled_circle(
            x, y + 5*s, 3*s,
            al_map_rgb(25, 25, 40)
        );
    }
    else
    {
        // Fang
        al_draw_filled_triangle(
            x - 3*s, y + 3*s,
            x + 3*s, y + 3*s,
            x, y + 8*s,
            al_map_rgb(255, 255, 240)
        );
    }
}

void DrawStoneWall(float x, float y, float size, int row)
{
    const float edge = size * (3.0f / 32.0f);
    const float centerY = y + size / 2.0f;

    // Main stone surface
    al_draw_filled_rectangle(
        x, y, x + size, y + size,
        al_map_rgb(128, 125, 118)
    );

    // Top highlight
    al_draw_filled_rectangle(
        x, y, x + size, y + edge,
        al_map_rgb(172, 169, 162)
    );

    // Left highlight
    al_draw_filled_rectangle(
        x, y, x + edge, y + size,
        al_map_rgb(160, 157, 150)
    );

    // Bottom shadow
    al_draw_filled_rectangle(
        x, y + size - edge, x + size, y + size,
        al_map_rgb(76, 74, 70)
    );

    // Right shadow
    al_draw_filled_rectangle(
        x + size - edge, y, x + size, y + size,
        al_map_rgb(84, 82, 78)
    );

    // Horizontal mortar line
    al_draw_line(
        x + edge, centerY,
        x + size - edge, centerY,
        al_map_rgb(92, 90, 86),
        1.5f
    );

    // Alternate the upper vertical joint by row
    const float jointX =
        x + size * (row % 2 == 0 ? 0.35f : 0.65f);

    al_draw_line(
        jointX, y + edge,
        jointX, centerY,
        al_map_rgb(92, 90, 86),
        1.5f
    );
}

void DrawMedievalPanel(float x, float y, float width, float height)
{
    // Dark wooden background
    al_draw_filled_rectangle(
        x, y, x + width, y + height,
        al_map_rgb(48, 31, 24)
    );

    // Horizontal wood grain
    for (float lineY = y + 10; lineY < y + height - 4; lineY += 12)
    {
        al_draw_line(
            x + 5, lineY,
            x + width - 5, lineY,
            al_map_rgb(62, 40, 29),
            1.0f
        );
    }

    // Outer gold border
    al_draw_rectangle(
        x + 2, y + 2,
        x + width - 2, y + height - 2,
        al_map_rgb(190, 145, 55),
        3.0f
    );

    // Inner border
    al_draw_rectangle(
        x + 6, y + 6,
        x + width - 6, y + height - 6,
        al_map_rgb(110, 77, 35),
        1.0f
    );

    // Gold corner rivets
    const ALLEGRO_COLOR gold = al_map_rgb(225, 180, 75);

    al_draw_filled_circle(x + 10, y + 10, 2, gold);
    al_draw_filled_circle(x + width - 10, y + 10, 2, gold);
    al_draw_filled_circle(x + 10, y + height - 10, 2, gold);
    al_draw_filled_circle(
        x + width - 10, y + height - 10, 2, gold
    );
}

int main()
{
    constexpr int TILE_SIZE = 32;
    constexpr int HUD_HEIGHT = 72;

    std::vector<std::string> maze = {
    "#####################",
    "#O........#........O#",
    "#.###.###.#.###.###.#",
    "#.# #.#.......#.# #.#",
    "#.###.#.#####.#.###.#",
    "#...................#",
    "#.###.#.#####.#.###.#",
    "#.....#...#...#.....#",
    "#####.### # ###.#####",
    "#.......#G G#.......#",
    "#.#####.#####.#####.#",
    "#.......G   G.......#",
    "#.#####.#####.#####.#",
    "#.........#.........#",
    "#.###.###.#.###.###.#",
    "#...#.....P.....#...#",
    "###.#.#.#####.#.#.###",
    "#.....#...#...#.....#",
    "#.#######.#.#######.#",
    "#O.................O#",
    "#####################"
};

    const int mazeRows = static_cast<int>(maze.size());
    const int mazeCols = static_cast<int>(maze[0].size());

    for (const std::string& row : maze)
    {
        if (static_cast<int>(row.size()) != mazeCols)
            {
                std::cerr << "Maze rows must have equal widths.\n";
                return 1;
            }
    }

    GridPosition playerSpawn{-1, -1};
    std::vector<GridPosition> ghostSpawns;

    int playerSpawnCount = 0;
    int pelletsRemaining = 0;

    int score = 0;
    constexpr int PELLET_POINTS = 10;

    for (int row = 0; row < mazeRows; ++row){
        for (int col = 0; col < mazeCols; ++col){
            char& tile = maze[row][col];

            if (tile == 'P'){
                playerSpawn = {row, col};
                ++playerSpawnCount;

                tile = ' ';
            }
            else if (tile == 'G'){
                ghostSpawns.push_back({row, col});
                tile = ' ';
            }
            else if (tile == '.' || tile == 'O'){
                ++pelletsRemaining;
            }
        }
    }

    if (playerSpawnCount != 1 || ghostSpawns.size() < 4){
        std::cerr << "Maze needs exactly one player spawn and at least four ghost spawns";
        return -1;
    }

    const std::vector<std::string> initialMaze = maze;
    const int initialPelletCount = pelletsRemaining;

    constexpr int STARTING_LIVES = 3;
    constexpr int POWER_PELLET_POINTS = 50;
    constexpr int GHOST_POINTS = 200;

    // The timer runs at 60 updates/sec
    constexpr int FRIGHTENED_DURATION_TICKS = 6 * 60;
    constexpr int GHOST_RESPAWN_TICKS = 2 * 60;

    int lives = STARTING_LIVES;
    int frightenedTicks = 0;

    GameState gameState = GameState::Start;

    std::cout << "Maze dimensions: "
          << mazeRows << " rows x "
          << mazeCols << " columns\n";

    std::cout << "Player spawn: ("
          << playerSpawn.row << ", "
          << playerSpawn.col << ")\n";

    std::cout << "Ghost count: " << ghostSpawns.size() << '\n';
    std::cout << "Pellets remaining: " << pelletsRemaining << '\n';

    // Current position should change as the player moves
    // The original spawn position should remain unchanged
    GridPosition playerPosition = playerSpawn;
    GridPosition playerDirection{0, 1};
    TileMotion playerMotion;
    ResetMotion(playerMotion, playerSpawn, TILE_SIZE);
    bool playerPaused = false;

    Direction currentDirection = Direction::None;
    Direction requestedDirection = Direction::None;

    // Number of timer ticks to traverse one tile
    constexpr int MOVE_DELAY_TICKS = 8;
    int movementCooldown = 0;

    constexpr int GHOST_MOVE_DELAY_TICKS = 14;

    // initialize Allegro
    if (!al_init())
    {
        std::cerr << "Failed to initialize Allegro!";
        return 1;
    }

    // initialize Allegro primitives add-on
    if (!al_init_primitives_addon())
    {
        std::cerr << "Failed to initialize the primitives addon.\n";
        al_uninstall_system();
        return 1;
    }   

    // Enable keyboard input
    if (!al_install_keyboard())
    {
        std::cerr << "Failed to enable keyboard input!";
        al_uninstall_system();
        return 1;
    }

    // Initialize audio and codec addons
    if (!al_install_audio()) {
        std::cerr << "Failed to initialize audio!\n";
        al_uninstall_system();
        return 1;
    }

    if (!al_init_acodec_addon()) {
        std::cerr << "Failed to initialize audio codecs!\n";
        al_uninstall_audio();
        al_uninstall_system();
        return 1;
    }

    // Reserve 1 voice on the default mixer (increase this later if you add sound effects)
    if (!al_reserve_samples(1)) {
        std::cerr << "Failed to reserve audio samples!\n";
        al_uninstall_audio();
        al_uninstall_system();
        return 1;
    }

    // Load background music (make sure music.ogg is in your working directory)
    ALLEGRO_AUDIO_STREAM* bgm = al_load_audio_stream("src/music.ogg", 4, 2048);
    if (!bgm) {
        std::cerr << "Failed to load music.ogg!\n";
    } else {
        al_set_audio_stream_playmode(bgm, ALLEGRO_PLAYMODE_LOOP);
        al_set_audio_stream_gain(bgm, 0.5f); // Volume: 0.0f (mute) to 1.0f (full)
        al_attach_audio_stream_to_mixer(bgm, al_get_default_mixer());
    }

    std::vector<Ghost> ghosts = {
        {ghostSpawns[0], ghostSpawns[0], ghostSpawns[0], al_map_rgb(255, 40, 40),   GhostPersonality::Red, 0},
        {ghostSpawns[1], ghostSpawns[1], ghostSpawns[1], al_map_rgb(255, 184, 255), GhostPersonality::Pink,  0},
        {ghostSpawns[2], ghostSpawns[2], ghostSpawns[2], al_map_rgb(0, 255, 255),   GhostPersonality::Cyan,    0},
        {ghostSpawns[3], ghostSpawns[3], ghostSpawns[3], al_map_rgb(255, 165, 0),   GhostPersonality::Orange,  0}
    };

    for (Ghost& ghost : ghosts) {
        ResetMotion(ghost.motion, ghost.position, TILE_SIZE);
    }

    auto resetPositions = [&]()
    {
        playerPosition = playerSpawn;
        ResetMotion(playerMotion, playerSpawn, TILE_SIZE);
        playerPaused = false;
        playerDirection = {0, 1};

        currentDirection = Direction::None;
        requestedDirection = Direction::None;
        movementCooldown = MOVE_DELAY_TICKS;

        frightenedTicks = 0;

        for (Ghost& ghost : ghosts){
            ghost.position = ghost.spawnPosition;
            ResetMotion(ghost.motion, ghost.spawnPosition, TILE_SIZE);
            ghost.previousPosition = ghost.spawnPosition;
            ghost.movementCooldown = GHOST_MOVE_DELAY_TICKS;
            ghost.respawnTicks = 0;
        }
    };

    // Start a whole new game
    auto startNewGame = [&](){
        maze = initialMaze;
        pelletsRemaining = initialPelletCount;
        score = 0;
        lives = STARTING_LIVES;

        resetPositions();

        gameState = pelletsRemaining == 0
            ? GameState::Won
            : GameState::Playing;
    };

    auto resolveCollisions = [&](bool swept = false) -> bool {
        for (Ghost& ghost : ghosts){
            if (ghost.respawnTicks > 0){
                continue;
            }

            const bool touching = MotionTouches(
                playerMotion, ghost.motion, TILE_SIZE * 0.60f, swept);

            if (!touching){
                continue;
            }

            if (frightenedTicks > 0){
                score += GHOST_POINTS;

                ghost.position = ghost.spawnPosition;
            ResetMotion(ghost.motion, ghost.spawnPosition, TILE_SIZE);
                ghost.previousPosition = ghost.spawnPosition;
                ghost.movementCooldown = GHOST_MOVE_DELAY_TICKS;
                ghost.respawnTicks = GHOST_RESPAWN_TICKS;
            }
            else
            {
                --lives;
                resetPositions();

                if (lives == 0){
                    gameState = GameState::GameOver;
                }

                return true;
            }
        }

        return false;
    };

    // Create window, timer, queue
    ALLEGRO_DISPLAY* display = al_create_display(mazeCols * TILE_SIZE, mazeRows * TILE_SIZE + HUD_HEIGHT);
    ALLEGRO_TIMER* timer = al_create_timer(1.0 / 60.0);
    ALLEGRO_EVENT_QUEUE* eventQueue = al_create_event_queue();

    if (!display || !timer || !eventQueue)
    {
        std::cerr << "Failed to create game resources!";

        if (eventQueue) al_destroy_event_queue(eventQueue);
        if (timer) al_destroy_timer(timer);
        if (display) al_destroy_display(display);

        al_uninstall_system();
        return 1;
    }

    al_init_font_addon();

    ALLEGRO_FONT* font = al_create_builtin_font();

    if (!font){
        std::cerr << "Failed to create the font!";

        if (bgm) al_destroy_audio_stream(bgm);
        al_destroy_event_queue(eventQueue);
        al_destroy_timer(timer);
        al_destroy_display(display);

        al_uninstall_audio();
        al_shutdown_font_addon();
        al_shutdown_primitives_addon();
        al_uninstall_system();

        return 1;
    }

    al_set_window_title(display, "Pacman");

    // Send window, keyboard, and timer events to one queue
    al_register_event_source(
        eventQueue, al_get_display_event_source(display));

    al_register_event_source(
        eventQueue, al_get_keyboard_event_source());

    al_register_event_source(
        eventQueue, al_get_timer_event_source(timer));

    // Track game state and which keys are held
    bool running = true;
    bool redraw = true;

    // Timer events begin only after this call
    al_start_timer(timer);

    // Main game loop
    while (running)
    {
        ALLEGRO_EVENT event;
        al_wait_for_event(eventQueue, &event);

        switch (event.type)
        {
            case ALLEGRO_EVENT_DISPLAY_CLOSE:
                running = false;
                break;

            case ALLEGRO_EVENT_KEY_DOWN:
            {
                const int key = event.keyboard.keycode;

                if (key == ALLEGRO_KEY_ESCAPE){
                    running = false;
                    break;
                }

                if (gameState == GameState::Start){
                    if (key == ALLEGRO_KEY_ENTER){
                        startNewGame();
                    }
                }
                else if (gameState == GameState::Won || gameState == GameState::GameOver){
                    if (key == ALLEGRO_KEY_R){
                        startNewGame();
                    }
                }
                else
                {
                    switch (key)
                    {
                        case ALLEGRO_KEY_UP:
                            playerPaused = false;
                            requestedDirection = Direction::Up;
                            break;
                        
                        case ALLEGRO_KEY_DOWN:
                            playerPaused = false;
                            requestedDirection = Direction::Down;
                            break;

                        case ALLEGRO_KEY_LEFT:
                            playerPaused = false;
                            requestedDirection = Direction::Left;
                            break;

                        case ALLEGRO_KEY_RIGHT:
                            playerPaused = false;
                            requestedDirection = Direction::Right;
                            break;
                    }
                }

                redraw = true;
                break;
            }


            case ALLEGRO_EVENT_DISPLAY_SWITCH_OUT:
                // Freeze the knight at its current pixel position until an arrow is pressed.
                playerPaused = true;
                currentDirection = Direction::None;
                requestedDirection = Direction::None;
                movementCooldown = 0;
                break;

            case ALLEGRO_EVENT_TIMER:
            {
                redraw = true;

                if (gameState != GameState::Playing){
                    break;
                }

                if (frightenedTicks > 0){
                    --frightenedTicks;
                }

                for (Ghost& ghost : ghosts){
                    if (ghost.respawnTicks > 0){
                        --ghost.respawnTicks;
                    }
                }

                if (resolveCollisions()){
                    break;
                }

                playerMotion.frameStart = playerMotion.pixel;
                for (Ghost& ghost : ghosts) {
                    ghost.motion.frameStart = ghost.motion.pixel;
                }

                bool playerArrived = false;
                if (!playerPaused) {
                    if (movementCooldown > 0) --movementCooldown;
                    if (movementCooldown == 0) {
                        // A queued turn may be accepted only at a tile center
                        if (!playerMotion.moving) {
                            if (CanMove(maze, playerPosition, requestedDirection)) {
                                currentDirection = requestedDirection;
                                requestedDirection = Direction::None;
                            }
                            if (CanMove(maze, playerPosition, currentDirection)) {
                                const GridPosition next = GetNextPosition(
                                    playerPosition, currentDirection);
                                playerDirection = {next.row - playerPosition.row,
                                                   next.col - playerPosition.col};
                                BeginMove(playerMotion, next);
                            }
                        }
                        playerArrived = AdvanceMotion(
                            playerMotion, playerPosition,
                            static_cast<float>(TILE_SIZE) / MOVE_DELAY_TICKS,
                            TILE_SIZE);
                    }
                }

                // Items are collected on arrival, not when a move starts
                if (playerArrived) {
                    char& tile = maze[playerPosition.row][playerPosition.col];
                    if (tile == '.' || tile == 'O') {
                        const bool sword = tile == 'O';
                        tile = ' ';
                        score += sword ? POWER_PELLET_POINTS : PELLET_POINTS;
                        --pelletsRemaining;
                        if (sword) frightenedTicks = FRIGHTENED_DURATION_TICKS;
                    }
                }

                if (pelletsRemaining == 0){
                    gameState = GameState::Won;
                    currentDirection = Direction::None;
                    requestedDirection = Direction::None;
                    break;
                }

                for (Ghost& ghost : ghosts){
                    if (ghost.respawnTicks > 0){
                        continue;
                    }

                    if (ghost.movementCooldown > 0){
                        --ghost.movementCooldown;
                    }

                    if (ghost.movementCooldown != 0){
                        continue;
                    }

                    const bool frightened = frightenedTicks > 0;
                    if (!ghost.motion.moving) {
                        const GridPosition directions[4] = {
                            {-1, 0},
                            {1, 0},
                            {0, -1},
                            {0, 1}
                        };



                        const GridPosition targetTile = frightened
                            ? playerPosition
                            : getGhostTarget(ghost, playerPosition, playerDirection);
                    
                        GridPosition bestMove = ghost.position;
                        int bestDistance = 0;
                        bool foundMove = false;

                        for (const GridPosition& direction : directions){
                            const GridPosition candidate {
                                ghost.position.row + direction.row,
                                ghost.position.col + direction.col
                            };

                            const bool insideMaze = 
                                candidate.row >= 0 && candidate.row < mazeRows &&
                                candidate.col >= 0 && candidate.col < mazeCols;

                            if (!insideMaze || maze[candidate.row][candidate.col] == '#'){
                                continue;
                            }

                            const bool backtracking =
                                candidate.row == ghost.previousPosition.row &&
                                candidate.col == ghost.previousPosition.col;

                            if (backtracking){
                                continue;
                            }

                            const int distance = manhattanDistance(candidate, targetTile);

                            const bool betterMove = !foundMove || (frightened && distance > bestDistance) || (!frightened && distance < bestDistance);

                            if (betterMove){
                                bestMove = candidate;
                                bestDistance = distance;
                                foundMove = true;
                            }
                        }

                        if (!foundMove){
                            bestMove = ghost.previousPosition;
                        }

                        if (bestMove.row != ghost.position.row ||
                            bestMove.col != ghost.position.col) {
                            BeginMove(ghost.motion, bestMove);
                        }
                    } // Direction selection only at a tile center

                    const GridPosition departure = ghost.position;
                    const float speed = static_cast<float>(TILE_SIZE) /
                        (GHOST_MOVE_DELAY_TICKS * (frightened ? 2.0f : 1.0f));
                    if (AdvanceMotion(ghost.motion, ghost.position, speed, TILE_SIZE)) {
                        ghost.previousPosition = departure;
                    }
                }

                resolveCollisions(true);
                break;
            }
        }

        // Draw once pending events have been processed
        if (running && redraw && al_is_event_queue_empty(eventQueue))
        {
            // Clears the previous frame
            al_clear_to_color(al_map_rgb(0, 0, 0));

            // TODO: draw the maze, player, ghosts, and score
            for (int row = 0; row < mazeRows; ++row){
                for (int col = 0; col < mazeCols; ++col){
                    const float x = col * TILE_SIZE;
                    const float y = row * TILE_SIZE;

                    const float centerX = x + TILE_SIZE / 2.0f;
                    const float centerY = y + TILE_SIZE / 2.0f;

                    if (maze[row][col] == '#'){
                        DrawStoneWall(x, y, TILE_SIZE, row);
                    }
                    else if (maze[row][col] == '.'){
                        al_draw_filled_circle(
                            centerX,
                            centerY,
                            4.0f,
                            al_map_rgb(240, 185, 35)
                        );

                        al_draw_filled_rectangle(
                            centerX - 0.7f, centerY - 2.5f,
                            centerX + 0.7f, centerY + 2.5f,
                            al_map_rgb(255, 240, 150)
                        );
                    }
                    else if(maze[row][col] == 'O'){
                        DrawSword(centerX, centerY, TILE_SIZE);
                    }
                    // if Empty, the path can remain black
                }
            }

            const float playerX = playerMotion.pixel.x;

            const float playerY = playerMotion.pixel.y;

            // Draw the Knight character
            DrawKnight(
                playerX,
                playerY,
                TILE_SIZE,
                frightenedTicks > 0
            );

            for (const Ghost& ghost : ghosts) {
                const float ghostX = ghost.motion.pixel.x;
                const float ghostY = ghost.motion.pixel.y;

                const bool inactive = ghost.respawnTicks > 0;
                const bool frightened = frightenedTicks > 0 && !inactive;

                const ALLEGRO_COLOR monsterColor = 
                    inactive
                        ? al_map_rgb(100, 100, 100)
                        : frightened
                            ? al_map_rgb(50, 80, 255)
                            : ghost.color;

                DrawMonster(
                    ghostX,
                    ghostY,
                    TILE_SIZE,
                    monsterColor,
                    frightened
                );

            }

            const float hudY = mazeRows * TILE_SIZE;
            const float windowWidth = mazeCols * TILE_SIZE;

            const ALLEGRO_COLOR parchment = al_map_rgb(235, 220, 180);
            const ALLEGRO_COLOR gold = al_map_rgb(225, 180, 75);

            DrawMedievalPanel(0, hudY, windowWidth, HUD_HEIGHT);

            // first row
            al_draw_textf(
                font, gold,
                20, hudY + 17,
                0,
                "TREASURE: %d",
                score
            );

            al_draw_textf(
                font, parchment,
                windowWidth / 2.0f, hudY + 17,
                ALLEGRO_ALIGN_CENTER,
                "LIVES: %d",
                lives
            );

            al_draw_textf(
                font, parchment,
                windowWidth - 20, hudY + 17,
                ALLEGRO_ALIGN_RIGHT,
                "ITEMS LEFT: %d",
                pelletsRemaining
            );

            // second
            if (gameState == GameState::Playing && frightenedTicks > 0){
                al_draw_textf(
                    font, gold,
                    20, hudY + 30,
                    0,
                    "ENCHANTED SWORD: %.1fs",
                    frightenedTicks / 60.0
                );

                const float barX = 20;
                const float barY = hudY + 53;
                const float barWidth = windowWidth - 40;

                const float fraction = static_cast<float>(frightenedTicks) / FRIGHTENED_DURATION_TICKS;

                al_draw_filled_rectangle(
                    barX, barY,
                    barX + barWidth, barY + 6,
                    al_map_rgb(25, 19, 17)
                );

                al_draw_filled_rectangle(
                    barX, barY,
                    barX + barWidth * fraction, barY + 6,
                    gold
                );
            }
            else
            {
                al_draw_text(
                    font, parchment,
                    windowWidth / 2.0f, hudY + 43,
                    ALLEGRO_ALIGN_CENTER,
                    "Claim your treasure and survive!"
                );
            }

            if (gameState != GameState::Playing){
                const float mazeHeight = mazeRows * TILE_SIZE;

                const float panelWidth = windowWidth - 64;
                const float panelHeight = 250;

                const float panelX = (windowWidth - panelWidth) / 2.0f;
                const float panelY = (mazeHeight - panelHeight) / 2.0f;
                const float centerX = windowWidth / 2.0f;

                DrawMedievalPanel(
                    panelX, panelY,
                    panelWidth, panelHeight
                );

                const float shieldY = panelY + 37;

                al_draw_filled_rectangle(
                    centerX - 18, shieldY - 15,
                    centerX + 18, shieldY + 8,
                    al_map_rgb(120, 30, 40)
                );

                al_draw_filled_triangle(
                    centerX - 18, shieldY + 8,
                    centerX + 18, shieldY + 8,
                    centerX, shieldY + 28,
                    al_map_rgb(120, 30, 40)
                );

                al_draw_filled_rectangle(
                    centerX - 2, shieldY - 10,
                    centerX + 2, shieldY + 17,
                    gold
                );

                al_draw_filled_rectangle(
                    centerX - 11, shieldY - 2,
                    centerX + 11, shieldY + 2,
                    gold
                );

                const char* title = "";
                const char* message = "";
                const char* action = "";

                if (gameState == GameState::Start){
                    title = "PAC-KNIGHT";
                    message = "Claim your earned treasure";
                    action = "Press ENTER to begin your conquest";
                }
                else if (gameState == GameState::Won){
                    title = "YOU HAVE CLAIMED YOUR TREASURE";
                    message= "You have fulfilled your conquest.";
                    action = "Press R to embark once more";
                }
                else {
                    title = "THE KNIGHT HAS FALLEN";
                    message = "Your duty shall not conclude here...";
                    action = "Press R to get back up";
                }

                // Title
                al_draw_text(
                    font, gold,
                    centerX, panelY + 82,
                    ALLEGRO_ALIGN_CENTER,
                    title
                );

                // diveder
                al_draw_line(
                    panelX + 30, panelY + 104,
                    panelX + panelWidth - 30, panelY + 104,
                    al_map_rgb(150, 110, 45),
                    2.0f
                );

                al_draw_text(
                    font, parchment,
                    centerX, panelY + 121,
                    ALLEGRO_ALIGN_CENTER,
                    message
                );

                if (gameState == GameState::Start){
                    al_draw_text(
                        font, parchment,
                        centerX, panelY + 145,
                        ALLEGRO_ALIGN_CENTER,
                        "Arrow keys to move. Swords give your adversary fear."
                    );
                }
                else {
                    al_draw_textf(
                        font, gold,
                        centerX, panelY + 145,
                        ALLEGRO_ALIGN_CENTER,
                        "TREASURE EARNED: %d",
                        score
                    );
                }

                al_draw_text(
                    font, parchment,
                    centerX, panelY  +183,
                    ALLEGRO_ALIGN_CENTER,
                    action
                );

                al_draw_text(
                    font, al_map_rgb(180, 160, 125),
                    centerX, panelY + 211,
                    ALLEGRO_ALIGN_CENTER,
                    "ESC to conclude your conquest"
                );
            }

            al_flip_display();
            redraw = false;
        }
    }

    // Clean up
    al_stop_timer(timer);
    al_destroy_font(font);
    al_destroy_event_queue(eventQueue);
    al_destroy_timer(timer);
    al_destroy_display(display);
    if (bgm) {
    al_destroy_audio_stream(bgm);
    }
    al_uninstall_audio();
    al_shutdown_font_addon();
    al_shutdown_primitives_addon();
    al_uninstall_system();

    return 0;
}