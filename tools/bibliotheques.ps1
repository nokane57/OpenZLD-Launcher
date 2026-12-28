# Récupère les bibliothèques nécessaires, telles que RT64 (licence MIT) les rassemble, dans third_party/rt64, à des versions figées.
# Rien n'est exécuté : git vérifie chaque contenu par son empreinte. Le commit de RT64 fige aussi ceux de ses sous-modules.
param([ValidateSet('jeu', 'launcher', 'upscaler')][string]$Pour = 'launcher') # le launcher et l'Upscaler se passent du rendu
$ErrorActionPreference = 'Stop'
$commit = 'd9817c68ffd7328cd0af383af124971489366e18'
$root = (Resolve-Path "$PSScriptRoot/..").Path
$rt64 = "$root/third_party/rt64"

function Invoke-Git {
    & git -c core.longpaths=true -c core.autocrlf=false -c advice.detachedHead=false @args
    if ($LASTEXITCODE) { throw "git $args : échec" }
}

if (-not (Test-Path "$rt64/.git")) {
    New-Item -ItemType Directory -Force $rt64 > $null
    Invoke-Git -C $rt64 init --quiet
    Invoke-Git -C $rt64 remote add origin https://github.com/rt64/rt64
}
Invoke-Git -C $rt64 fetch --quiet --depth 1 origin $commit
Invoke-Git -C $rt64 checkout --quiet $commit

# Volontairement absents : mupen64plus-core (GPL, inutile hors module d'émulateur) et spirv-cross (macOS seulement).
$names = 'imgui', 'nativefiledialog-extended', 'stb', 'zstd'
if ($Pour -ne 'launcher') { $names += 'hlslpp', 'xxHash' }
if ($Pour -eq 'jeu') { $names += 'ddspp', 'dxc', 'im3d', 'implot', 'plume', 're-spirv' }
$modules = $names |
    ForEach-Object { "src/contrib/$_" }
Invoke-Git -C $rt64 submodule --quiet update --init --depth 1 --jobs 4 @modules
if ($Pour -eq 'jeu') { foreach ($m in 'plume', 're-spirv') { Invoke-Git -C "$rt64/src/contrib/$m" submodule --quiet update --init --depth 1 --jobs 4 } }

# De ce dépôt de bibliothèques Windows, seule SDL2 (licence zlib) sert ; Linux a la sienne.
if ($IsLinux) { Write-Output "RT64 $commit prêt dans $rt64"; exit 0 }
$deps = 'src/contrib/mupen64plus-win32-deps'
$pinned = (& git -C $rt64 rev-parse "HEAD:$deps")
if (-not (Test-Path "$rt64/$deps/.git")) {
    Invoke-Git -C "$rt64/$deps" init --quiet
    Invoke-Git -C "$rt64/$deps" remote add origin https://github.com/mupen64plus/mupen64plus-win32-deps
}
Invoke-Git -C "$rt64/$deps" sparse-checkout set SDL2-2.26.3
Invoke-Git -C "$rt64/$deps" fetch --quiet --depth 1 --filter=blob:none origin $pinned
Invoke-Git -C "$rt64/$deps" checkout --quiet $pinned
Write-Output "RT64 $commit prêt dans $rt64"
