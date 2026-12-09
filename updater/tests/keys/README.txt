TEST key pairs of the manifest's signature (sf6sign.exe keygen). Public on purpose: the offline tests sign their manifests with
them (updater/tests/run_e2e.py, tools/sorter/tests/manager_install_test.py through build\sf6sign.exe sign; update_test.cpp in
process, test_keys.hpp). Only the test builds trust test_active and test_standby (SF6UP_TEST_KEYS); test_unknown is trusted by
none. The release keys' private halves are never in the repository (updater/README.md, Signing).
