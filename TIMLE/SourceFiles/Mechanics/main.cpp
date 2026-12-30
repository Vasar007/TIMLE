#include <cstdlib>
#include <iostream>
#include <stdexcept>

#include "Mechanics/application.hpp"


int main(int argc, char** argv)
{
    try
    {
        if (argc > 1)
        {
#ifdef TIMLE_DEVELOPER
            Application app;
            app.runReplay(argc, argv);
#else
            std::cerr << "Build with TIMLE_DEVELOPER=ON to use " << argv[1] << ".\n";
            return EXIT_FAILURE;
#endif
        }
        else
        {
            Application app;
            app.run();
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "TIMLE: " << e.what() << '\n';
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
