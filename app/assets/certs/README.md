# CA bundle

`cacert.pem` is Mozilla's root certificate list as packaged by
[certifi](https://pypi.org/project/certifi/) 2026.11.20 (MPL-2.0). The engine's
HTTPS client (`engine/src/vaachak_http.cpp`) verifies catalog sites against it,
because BlackBerry 10's own certificate store no longer covers today's sites.

Refresh it with `pip download certifi --no-deps` and copy `certifi/cacert.pem`.
