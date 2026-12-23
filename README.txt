TwinFilter: how to build on your Mac

1. Install Xcode from the App Store and open it once.
2. Install CMake (cmake.org, or "brew install cmake" if you use Homebrew).
   For the cmake.org app, also run:
   sudo "/Applications/CMake.app/Contents/bin/cmake-gui" --install
3. Unzip this folder. In Terminal, type "cd " (with a space), drag the folder
   onto the window and press Return.
4. Run these (the first one downloads JUCE, so you need internet):
   cmake -B build -G Xcode
   cmake --build build --config Release
5. The AU is copied to ~/Library/Audio/Plug-Ins/Components.
   Restart your DAW. Look under manufacturer "Homemade".

If a step fails, copy the first error message and send it to me.
