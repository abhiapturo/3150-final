#include <allegro5/allegro.h>
#include <allegro5/allegro_primitives.h>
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

enum class Direction
{
    None,
    Up,
    Down,
    Left,
    Right
};

// Return the neighboring tile in the given direction.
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

// Check boundaries before accessing the destination tile.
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

int main()
{
    constexpr int TILE_SIZE = 32;
    constexpr int HUD_HEIGHT = 48;

    std::vector<std::string> maze = {
    "###############",
    "#P............#",
    "#.###.###.###.#",
    "#.............#",
    "#.###.#.#.###.#",
    "#.....#.#.....#",
    "###.#.....#.###",
    "#...#GGGG.#...#",
    "#.###.###.###.#",
    "#.............#",
    "###############"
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
            else if (tile == '.'){
                ++pelletsRemaining;
            }
        }
    }

    if (playerSpawnCount != 1 || ghostSpawns.size() < 4){
        std::cerr << "Maze needs exactly one player spawn and at least four ghost spawns";
        return -1;
    }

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

    Direction currentDirection = Direction::None;
    Direction requestedDirection = Direction::None;

    // Minimum number of ticks between moves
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
    bool won = (pelletsRemaining == 0);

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
                switch (event.keyboard.keycode){
                    case ALLEGRO_KEY_UP:
                        requestedDirection = Direction::Up;
                        break;

                    case ALLEGRO_KEY_DOWN:
                        requestedDirection = Direction::Down;
                        break;

                    case ALLEGRO_KEY_LEFT:
                        requestedDirection = Direction::Left;
                        break;

                    case ALLEGRO_KEY_RIGHT:
                        requestedDirection = Direction::Right;
                        break;

                    case ALLEGRO_KEY_ESCAPE:
                        running = false;
                        break;
                }

                break;
            }


            case ALLEGRO_EVENT_DISPLAY_SWITCH_OUT:
                // Avoid stuck keys when switching to another window
                currentDirection = Direction::None;
                requestedDirection = Direction::None;
                movementCooldown = 0;
                break;

            case ALLEGRO_EVENT_TIMER:
            {
                if (won){
                    redraw = true;
                    break;
                }

                if (movementCooldown > 0){
                    --movementCooldown;
                }

                if (movementCooldown == 0){
                    if (CanMove(maze, playerPosition, requestedDirection)){
                        currentDirection = requestedDirection;

                        // Queued turn possible
                        requestedDirection = Direction::None;
                    }

                    if (CanMove(maze, playerPosition, currentDirection)){
                        const GridPosition nextPosition =
                            GetNextPosition(playerPosition, currentDirection);

                        playerDirection = {
                            nextPosition.row - playerPosition.row,
                            nextPosition.col - playerPosition.col
                        };

                        playerPosition = nextPosition;
                        movementCooldown = MOVE_DELAY_TICKS;

                        char& tile = maze[playerPosition.row][playerPosition.col];

                        if (tile == '.'){
                            tile = ' ';
                            score += PELLET_POINTS;
                            --pelletsRemaining;

                            std::cout << "Score: " << score
                                      << " | Pellets remaining: "
                                      << pelletsRemaining << '\n';
                        }
                    }
                }

                if (pelletsRemaining == 0){
                    won = true;
                    currentDirection = Direction::None;
                    requestedDirection = Direction::None;

                    redraw = true;
                    break;
                }

                for (Ghost& ghost : ghosts) {
                    if (ghost.movementCooldown > 0){
                        --ghost.movementCooldown;
                    }

                    if (ghost.movementCooldown == 0){

                        const GridPosition directions[4] = {
                            {-1, 0}, // Up
                            {1, 0},  // Down
                            {0, -1}, // Left
                            {0, 1}   // Right
                        };

                        const GridPosition targetTile = getExtendedGhostTarget(ghost, ghosts[0], playerPosition, playerDirection, mazeRows);

                        GridPosition bestMove = ghost.position;
                        int shortestDistance = 999999;
                        bool foundForwardMove = false;

                        for (const GridPosition& dir : directions) {
                            GridPosition candidate {
                                ghost.position.row + dir.row,
                                ghost.position.col + dir.col
                            };
                            
                            const bool insideMaze = candidate.row >= 0 && candidate.row < mazeRows &&
                                                    candidate.col >= 0 && candidate.col < mazeCols;
                            const bool isWall = !insideMaze || maze[candidate.row][candidate.col] == '#';
                            const bool isBacktrack = (candidate.row == ghost.previousPosition.row &&
                                                      candidate.col == ghost.previousPosition.col);

                            if (!isWall && !isBacktrack) {
                                int dist = manhattanDistance(candidate, targetTile);
                                if (dist < shortestDistance) {
                                    shortestDistance = dist;
                                    bestMove = candidate;
                                    foundForwardMove = true;
                                }
                            }    
                        }

                        if (!foundForwardMove) {
                            bestMove = ghost.previousPosition;
                        }
                        ghost.previousPosition = ghost.position;
                        ghost.position = bestMove;
                        ghost.movementCooldown = GHOST_MOVE_DELAY_TICKS;
                    }
                }

                bool caught = false;
                for (const Ghost& ghost : ghosts) {
                    if (playerPosition.row == ghost.position.row &&
                        playerPosition.col == ghost.position.col) {
                        caught = true;
                        break;
                    }
                }

                if (caught) {
                    std::cout << "Caught by a ghost!\n";
                    playerPosition = playerSpawn;
                    playerDirection = {0, 1};
                    movementCooldown = MOVE_DELAY_TICKS;

                    for (Ghost& ghost : ghosts) {
                        ghost.position = ghost.spawnPosition;
                        ghost.previousPosition = ghost.spawnPosition;
                        ghost.movementCooldown = GHOST_MOVE_DELAY_TICKS;
                    }
                }

                redraw = true;
                break;
            }
        }

        // Draw once pending events have been processed.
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
                        al_draw_filled_rectangle(
                            x,
                            y,
                            x + TILE_SIZE,
                            y + TILE_SIZE,
                            al_map_rgb(30, 60, 220)
                        );
                    }
                    else if (maze[row][col] == '.'){
                        al_draw_filled_circle(
                            centerX,
                            centerY,
                            3.0f,
                            al_map_rgb(255, 255, 255)
                        );
                    }
                    // if Empty, the path can remain black
                }
            }

            const float playerX = playerPosition.col * TILE_SIZE + TILE_SIZE / 2.0f;

            const float playerY = playerPosition.row * TILE_SIZE + TILE_SIZE / 2.0f;

            // Pacman's head
            al_draw_filled_circle(
                playerX,
                playerY,
                TILE_SIZE * 0.38f,
                al_map_rgb(255, 230, 0)
            );

            // Pacman's mouth
            al_draw_filled_triangle(
                playerX,
                playerY,
                playerX + TILE_SIZE * 0.45f,
                playerY - TILE_SIZE * 0.22f,
                playerX + TILE_SIZE * 0.45f,
                playerY + TILE_SIZE * 0.22f,
                al_map_rgb(0, 0, 0)
            );

            for (const Ghost& ghost : ghosts) {
                const float ghostX = ghost.position.col * TILE_SIZE + TILE_SIZE / 2.0f;
                const float ghostY = ghost.position.row * TILE_SIZE + TILE_SIZE / 2.0f;

                al_draw_filled_circle(
                    ghostX,
                    ghostY,
                    TILE_SIZE * 0.38f,
                    ghost.color
                );

                al_draw_filled_circle(ghostX - 4.0f, ghostY - 3.0f, 3.0f, al_map_rgb(255, 255, 255));
                al_draw_filled_circle(ghostX + 4.0f, ghostY - 3.0f, 3.0f, al_map_rgb(255, 255, 255));
                al_draw_filled_circle(ghostX - 4.0f, ghostY - 3.0f, 1.5f, al_map_rgb(20, 40, 200));
                al_draw_filled_circle(ghostX + 4.0f, ghostY - 3.0f, 1.5f, al_map_rgb(20, 40, 200));
            }

            const float hudY = mazeRows * TILE_SIZE;
            const float windowWidth = mazeCols * TILE_SIZE;

            al_draw_filled_rectangle(
                0,
                hudY,
                windowWidth,
                hudY + HUD_HEIGHT,
                al_map_rgb(20, 20, 30)
            );

            al_draw_textf(
                font,
                al_map_rgb(255, 255, 255),
                10,
                hudY + 10,
                0,
                "Score: %d",
                score
            );

            al_draw_textf(
                font,
                al_map_rgb(255, 255, 255),
                windowWidth - 10,
                hudY + 10,
                ALLEGRO_ALIGN_RIGHT,
                "Pellets: %d",
                pelletsRemaining
            );

            if (won)
            {
                al_draw_text(
                    font,
                    al_map_rgb(255, 230, 0),
                    windowWidth / 2.0f,
                    hudY + 28,
                    ALLEGRO_ALIGN_CENTER,
                    "YOU WIN! Press Escape to exit."
                );
            }

            al_flip_display();
            redraw = false;
        }
    }

    // Clean up.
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