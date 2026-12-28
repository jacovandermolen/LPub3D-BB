# User data folder

On Windows all user data is kept in `%APPDATA%\LPub3D-BB`, not in the folder of
the program: the settings (`config`), the edited parameter files (`extras`), the
LDraw archives (`libraries`) and the custom parts. A new version can therefore
be unpacked anywhere.

The first start takes over the data of the version in the program folder, or
else of the last used version in a folder next to it. The old files stay where
they are. Supplied files in `extras` are updated with each version, unless the
user has changed them.

Run the test (Qt Core only):

    qmake userdata.pro && make && ./tst_userdata

The Windows workflow also starts the real program with old settings next to it,
see "Check that settings are kept" in `.github/workflows/windows-build.yml`.
