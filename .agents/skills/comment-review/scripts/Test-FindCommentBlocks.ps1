# Regression test for .agents/skills/comment-review/scripts/Find-CommentBlocks.ps1.
# Creates temporary C++ fixtures under the system temp directory, removes them in finally, and
# verifies full-line grouping, literal/block-comment skipping, trailing comments, backslash
# continuation, rule-65 namespace closing suppression, and the broken-engine-comment-blocks/v3 shape.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$script:ScannerPath = Join-Path $PSScriptRoot 'Find-CommentBlocks.ps1'
$script:Utf8 = [Text.UTF8Encoding]::new($false)
$script:ExpectedRowKeys = @('path', 'startLine', 'endLine', 'charCount', 'kinds', 'firstLine', 'overlapsRegion')

function Assert-True([bool] $Condition, [string] $Message) {
	if (-not $Condition) {
		throw "Assertion failed: $Message"
	}
}

function Assert-Equal($Actual, $Expected, [string] $Message) {
	if ($Actual -cne $Expected) {
		throw "Assertion failed: $Message (expected '$Expected', got '$Actual')"
	}
}

function Assert-ArrayEqual([string[]] $Actual, [string[]] $Expected, [string] $Message) {
	$actualList = @($Actual)
	$expectedList = @($Expected)
	if ($actualList.Count -ne $expectedList.Count) {
		throw "Assertion failed: $Message (expected count $($expectedList.Count), got $($actualList.Count): [$($actualList -join ', ')])"
	}
	for ($i = 0; $i -lt $expectedList.Count; $i++) {
		if ($actualList[$i] -cne $expectedList[$i]) {
			throw "Assertion failed: $Message at index $i (expected '$($expectedList[$i])', got '$($actualList[$i])')"
		}
	}
}

function Invoke-FixtureScan([string] $Name, [string] $Content) {
	$tempFile = Join-Path ([IO.Path]::GetTempPath()) ("FindCommentBlocksTest_$([Guid]::NewGuid().ToString('N')).cpp")
	try {
		[IO.File]::WriteAllText($tempFile, $Content, $script:Utf8)
		$raw = & pwsh -NoProfile -NonInteractive -File $script:ScannerPath -Path $tempFile
		$exitCode = $LASTEXITCODE
		Assert-Equal $exitCode 0 "${Name}: scanner exit code"
		$doc = ($raw -join "`n") | ConvertFrom-Json
		Assert-Equal $doc.schemaVersion 'broken-engine-comment-blocks/v3' "${Name}: schemaVersion"
		Assert-Equal $doc.status 'pass' "${Name}: status"
		foreach ($block in @($doc.blocks)) {
			$keys = @($block.PSObject.Properties.Name)
			Assert-Equal $keys.Count $script:ExpectedRowKeys.Count "${Name}: row key count"
			foreach ($expectedKey in $script:ExpectedRowKeys) {
				Assert-True ($keys -ccontains $expectedKey) "${Name}: block missing key '$expectedKey'"
			}
			Assert-Equal $block.overlapsRegion $false "${Name}: WholeFile overlapsRegion"
		}
		return $doc
	}
	finally {
		if (Test-Path -LiteralPath $tempFile) {
			Remove-Item -LiteralPath $tempFile -Force
		}
	}
}

# (a) Consecutive full-line // lines merge into one multi-line block.
$doc = Invoke-FixtureScan 'full-line-merge' @"
// First line
    // Second line
// Third line
int value = 0;
"@
Assert-Equal $doc.counts.total 1 'full-line-merge: total'
$b = $doc.blocks[0]
Assert-Equal $b.startLine 1 'full-line-merge: startLine'
Assert-Equal $b.endLine 3 'full-line-merge: endLine'
Assert-Equal $b.firstLine '// First line' 'full-line-merge: firstLine'
Assert-Equal $b.charCount ('First line'.Length + 'Second line'.Length + 'Third line'.Length) 'full-line-merge: charCount'
Assert-ArrayEqual @($b.kinds) @() 'full-line-merge: kinds'

# (b) // inside double-quoted string, escaped quote before //, raw string literal, char literal, and /* */ block comment -> 0 blocks.
$doc = Invoke-FixtureScan 'ignore-literals-and-block-comments' @'
const char* a = "http://example.com";
const char* b = "escaped \" // not a comment";
const char* c = R"delim(raw // not a comment
line two // still raw)delim";
int d = '//';
/* block // comment
   // still in block comment */
int e = 42;
'@
Assert-Equal $doc.counts.total 0 'ignore-literals-and-block-comments: total'
Assert-Equal @($doc.blocks).Count 0 'ignore-literals-and-block-comments: blocks.Count'

# (c) String containing // followed by a real trailing // comment.
$doc = Invoke-FixtureScan 'string-then-trailing' 'const char* url = "http://example.com"; // real trailing'
Assert-Equal $doc.counts.total 1 'string-then-trailing: total'
$b = $doc.blocks[0]
Assert-Equal $b.startLine 1 'string-then-trailing: startLine'
Assert-Equal $b.endLine 1 'string-then-trailing: endLine'
Assert-Equal $b.firstLine '// real trailing' 'string-then-trailing: firstLine'
Assert-Equal $b.charCount 'real trailing'.Length 'string-then-trailing: charCount'
Assert-ArrayEqual @($b.kinds) @() 'string-then-trailing: kinds'

# (d) Full-line comment, trailing-comment code line, full-line comment on consecutive lines -> 3 separate blocks.
$doc = Invoke-FixtureScan 'no-merge-with-trailing' @"
// Before
int x = 1; // Inline
// After
"@
Assert-Equal $doc.counts.total 3 'no-merge-with-trailing: total'
Assert-Equal $doc.blocks[0].startLine 1 'no-merge-with-trailing: block 0 startLine'
Assert-Equal $doc.blocks[0].endLine 1 'no-merge-with-trailing: block 0 endLine'
Assert-Equal $doc.blocks[0].firstLine '// Before' 'no-merge-with-trailing: block 0 firstLine'
Assert-Equal $doc.blocks[1].startLine 2 'no-merge-with-trailing: block 1 startLine'
Assert-Equal $doc.blocks[1].endLine 2 'no-merge-with-trailing: block 1 endLine'
Assert-Equal $doc.blocks[1].firstLine '// Inline' 'no-merge-with-trailing: block 1 firstLine'
Assert-Equal $doc.blocks[2].startLine 3 'no-merge-with-trailing: block 2 startLine'
Assert-Equal $doc.blocks[2].endLine 3 'no-merge-with-trailing: block 2 endLine'
Assert-Equal $doc.blocks[2].firstLine '// After' 'no-merge-with-trailing: block 2 firstLine'

# (e) Code containing 'was' or 'TODO' before a benign trailing comment -> empty kinds; trailing TODO -> speculative.
$doc = Invoke-FixtureScan 'kinds-from-comment-only' @"
int was = 1; const char* TODO = "was TODO"; // benign note
int y = 2; // TODO tighten this
"@
Assert-Equal $doc.counts.total 2 'kinds-from-comment-only: total'
Assert-ArrayEqual @($doc.blocks[0].kinds) @() 'kinds-from-comment-only: benign kinds'
Assert-Equal $doc.blocks[0].firstLine '// benign note' 'kinds-from-comment-only: benign firstLine'
Assert-ArrayEqual @($doc.blocks[1].kinds) @('speculative') 'kinds-from-comment-only: speculative kinds'
Assert-Equal $doc.blocks[1].firstLine '// TODO tighten this' 'kinds-from-comment-only: speculative firstLine'

# (f) C++ digit separator before a trailing // comment -> 1 block emitted.
$doc = Invoke-FixtureScan 'digit-separator' "int limit = 1'000; // cap"
Assert-Equal $doc.counts.total 1 'digit-separator: total'
$b = $doc.blocks[0]
Assert-Equal $b.startLine 1 'digit-separator: startLine'
Assert-Equal $b.endLine 1 'digit-separator: endLine'
Assert-Equal $b.firstLine '// cap' 'digit-separator: firstLine'
Assert-Equal $b.charCount 'cap'.Length 'digit-separator: charCount'

# (g) Backslash-continued trailing // comment followed by another // comment -> 2 separate blocks.
$doc = Invoke-FixtureScan 'backslash-continued-trailing' @"
int x = 1; // line one \
continued text
// next comment
"@
Assert-Equal $doc.counts.total 2 'backslash-continued-trailing: total'
Assert-Equal $doc.blocks[0].startLine 1 'backslash-continued-trailing: block 0 startLine'
Assert-Equal $doc.blocks[0].endLine 2 'backslash-continued-trailing: block 0 endLine'
Assert-Equal $doc.blocks[0].firstLine '// line one \' 'backslash-continued-trailing: block 0 firstLine'
Assert-Equal $doc.blocks[0].charCount ('line one \'.Length + 'continued text'.Length) 'backslash-continued-trailing: block 0 charCount'
Assert-Equal $doc.blocks[1].startLine 3 'backslash-continued-trailing: block 1 startLine'
Assert-Equal $doc.blocks[1].endLine 3 'backslash-continued-trailing: block 1 endLine'
Assert-Equal $doc.blocks[1].firstLine '// next comment' 'backslash-continued-trailing: block 1 firstLine'

# (h) Exact rule-65 single and nested namespace closings suppressed; extra prose or non-closing-brace emitted.
$doc = Invoke-FixtureScan 'namespace-closing-filter' @"
namespace engine {
} // namespace engine
namespace engine::ui {
} // namespace engine::ui
} // namespace engine extra note
int v = 0; // namespace engine
"@
Assert-Equal $doc.counts.total 2 'namespace-closing-filter: total'
Assert-Equal $doc.blocks[0].startLine 5 'namespace-closing-filter: block 0 startLine'
Assert-Equal $doc.blocks[0].endLine 5 'namespace-closing-filter: block 0 endLine'
Assert-Equal $doc.blocks[0].firstLine '// namespace engine extra note' 'namespace-closing-filter: block 0 firstLine'
Assert-Equal $doc.blocks[1].startLine 6 'namespace-closing-filter: block 1 startLine'
Assert-Equal $doc.blocks[1].endLine 6 'namespace-closing-filter: block 1 endLine'
Assert-Equal $doc.blocks[1].firstLine '// namespace engine' 'namespace-closing-filter: block 1 firstLine'

# (i) Backslash-continuation segments keep leading whitespace and literal // in charCount.
$doc = Invoke-FixtureScan 'continuation-literal-slashes-charcount' @"
int x = 1; // opening \
// continued payload \
    indented text
"@
Assert-Equal $doc.counts.total 1 'continuation-literal-slashes-charcount: total'
$b = $doc.blocks[0]
Assert-Equal $b.startLine 1 'continuation-literal-slashes-charcount: startLine'
Assert-Equal $b.endLine 3 'continuation-literal-slashes-charcount: endLine'
Assert-Equal $b.firstLine '// opening \' 'continuation-literal-slashes-charcount: firstLine'
Assert-Equal $b.charCount ('opening \'.Length + '// continued payload \'.Length + '    indented text'.Length) 'continuation-literal-slashes-charcount: charCount'

Write-Output 'PASS: Test-FindCommentBlocks.ps1 (9/9 cases)'
exit 0
