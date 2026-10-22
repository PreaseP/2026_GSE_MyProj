# glTF loader dependencies

Vendored from the upstream projects on 2026-10-20. Headers are used directly; no package installation or network access is needed during builds or gameplay.

| Dependency | Pinned version | Source | License |
| --- | --- | --- | --- |
| cgltf | v1.15 | https://github.com/jkuhlmann/cgltf/tree/v1.15 | MIT, `cgltf/LICENSE` and header notice |
| nlohmann/json | v3.12.0 | https://github.com/nlohmann/json/tree/v3.12.0 | MIT, `nlohmann/LICENSE.MIT` and header notice |

`GltfAsset.cpp` is the only translation unit defining `CGLTF_IMPLEMENTATION`.
`ModelLibrary.cpp` uses nlohmann/json for the asset registry and authoring metadata.
Local changes to the vendored headers: none.
