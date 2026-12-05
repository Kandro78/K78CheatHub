# Writes every game's English cheat texts to src\TrainerApp\Lang\Cheats\en\<game>.json by running the offline game tests
# with K78_CHEAT_TEXTS=1 (tests\CheatTexts.cs). Then LangTests.CheatFiles_TranslateEveryEnglishList names each text a
# language file misses or no longer needs. Run it after a game's mod or module changes its rows.
#   .\tools\dump-cheat-texts.ps1          (every game)   .\tools\dump-cheat-texts.ps1 VS   (one key from check-trainer.ps1)
param([string]$Game)
$env:K78_CHEAT_TEXTS = '1'
try {
    $check = Join-Path $PSScriptRoot '..\..\tools\check-trainer.ps1'
    if ($Game) { & $check $Game } else { & $check -All }
    exit $LASTEXITCODE
}
finally { Remove-Item Env:K78_CHEAT_TEXTS -ErrorAction SilentlyContinue }
