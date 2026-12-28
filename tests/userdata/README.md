# User data folder

On Windows all user data is kept in `%APPDATA%\LPub3D-BB`, not in the folder of
the program: the settings (`config`), the edited parameter files (`extras`), the
LDraw archives (`libraries`) and the custom parts. A new version can therefore
be unpacked anywhere.

The first start asks which earlier version to take the data from: the one in the
program folder, those in the folders next to it, or another folder. In console
mode the most likely one is used. The old files stay where
they are. Supplied files in `extras` are updated with each version, unless the
user has changed them.

Run the test (Qt Core only):

    qmake userdata.pro && make && ./tst_userdata

The Windows workflow also starts the real program with old settings next to it,
see "Check that settings are kept" in `.github/workflows/windows-build.yml`.
