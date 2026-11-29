# Loop rules (c) to (e) with -Landing, after RoundSequence.ps1's (a) and (b), on a rebuilt first repository: its working
# tree holds the bytes the round snapshot part, (a), and (b) leave, and its loop is done with -Landing before (c)
# starts. Each rule continues in the repository the previous one left.
param([Parameter(Mandatory)][string] $ScratchRoot)
. (Join-Path $PSScriptRoot 'ScenarioCommon.ps1')

$first = New-FirstRepo
$repo = $first.Repo
$baseline = $first.Baseline
# (a)'s edits to a.cpp, which leave b.cpp at its baseline bytes, and (b)'s to doc.md.
Edit-File 'a.cpp' '// Adds two values.' '// Adds two integer values.'
Edit-File 'a.cpp' "#define FIRST 1`n#define SECOND 2" '#define FIRST 1 #define SECOND 2'
Edit-File 'doc.md' 'Second paragraph.' 'Second paragraph, edited.'
Edit-File 'doc.md' 'Third paragraph.' 'Third paragraph, edited.'
$common = @('-RepositoryRoot', $repo, '-Baseline', $baseline, '-Tier', '2', '-Landing')
Complete-Loop

'## (c)'
Edit-File 'doc.md' 'First paragraph, edited.' 'First paragraph, edited twice.'
$s = Start-LoopRound 'ordinary round'
$c = Close-LoopRound $s.Sha '/coherence-review=Medium'
Assert ($c.Text -match 'closed: check') 'ordinary Medium closes check'
Edit-File 'doc.md' 'edited twice.' 'edited thrice.'
$s = Start-LoopRound 'check round'
Assert ((Get-Message $s.Sha) -match 'Kind: check') 'round after the fix records Kind: check'
$c = Close-LoopRound $s.Sha '/coherence-review=Medium'
Assert ($c.Text -match 'closed: done' -and $c.Text -match '/create-follow-up-plans') 'check Medium closes done with the /create-follow-up-plans clause'
Complete-Loop
Edit-File 'doc.md' 'edited thrice.' 'edited four times.'
$s = Start-LoopRound 'ordinary round 2'
[void] (Close-LoopRound $s.Sha '/coherence-review=Low')
Edit-File 'doc.md' 'edited four times.' 'edited five times.'
$s = Start-LoopRound 'check round 2'
$c = Close-LoopRound $s.Sha '/coherence-review=High'
Assert ($c.Text -match 'closed: repeat') 'check High closes repeat'
Complete-Loop

'## (d)'
Edit-File 'a.cpp' 'return a + b + 0;' 'return a + b + 1;'
$s = Start-LoopRound 'code round'
$c = Close-LoopRound $s.Sha (Get-Owes $s.Text).Replace('/repo-code-review=none', '/repo-code-review=Medium')
Assert ($c.Text -match 'closed: check') 'code round Medium closes check'
Edit-File 'a.cpp' '// Adds two integer values.' '// Adds two int values.'
$s = Start-LoopRound 'comment-only fix after check'
Assert ((Get-Message $s.Sha) -match 'Phase: words' -and (Get-Message $s.Sha) -match 'Kind: check' -and $s.Text -match 'mechanic /comment-review') 'comment-only fix: words round, Kind: check, /comment-review'
[void] (Close-LoopRound $s.Sha (Get-Owes $s.Text)); Complete-Loop

'## (e)'
Edit-File 'doc.md' 'Second paragraph, edited.' 'Second paragraph, edited again.'
$s = Start-LoopRound 'tier 2 round'
$c = Close-LoopRound $s.Sha '/coherence-review=none,/foo=none'
Assert ($c.Code -eq 2 -and $c.Text -match 'printed no /foo row') 'adding /foo=none exits 2'
$c = Close-LoopRound $s.Sha '/coherence-review=none,/adversarial-review=High'
Assert ($c.Text -match 'closed: repeat') 'an added /adversarial-review=High closes repeat'
Complete-Loop
$r = Invoke-Steps $common
Show 'final default run' $r
