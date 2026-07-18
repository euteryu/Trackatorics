#include <SDL3/SDL_main.h>

#include "app/application.hpp"

int main(int /*argc*/, char* /*argv*/[]) {
    linie2::Application app;
    return app.run();
}
