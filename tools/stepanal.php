<?php
/* tool to analyze and recursively dump STEP files. Also reading STEP files is a real pain in the ass. */

function step_dump($id, $l = 0, $p = "")
{
    global $entities;
    global $parents;
    global $parentrel;
    $e = @$entities[$id];
    if($l >= 254) die("max level reached\n");
    if($parentrel) {
        $n = trim(explode("(", $e[0]=="("?substr($e,1):$e)[0]);
        if($p && $p != $n) $parents[$p."\t".$n] = 1;
        $p = $n;
    } else echo(str_repeat("| ",$l)."#".$id." ".$e."\n");
    $a = explode(",", str_replace("(", ",", str_replace(")", ",", $e)));
    foreach($a as $d)
        if(@trim($d)[0] == "#" && $id != intval(substr(trim($d),1)))
            step_dump(intval(substr(trim($d),1)), $l+1, $p);
}

if(!isset($_SERVER['argv'][2])) die(
    "php stepanal.php <step file> <entity id | entity type>\n".
    "php stepanal.php -p <step file1> [step file2] [step file3...]\n");

if($_SERVER['argv'][1] == "-p") {
    $files = array_slice($_SERVER['argv'], 2);
    $root = "CLOSED_SHELL";
    $parentrel = 1;
} else {
    $files[] = $_SERVER['argv'][1];
    $root = $_SERVER['argv'][2];
    $parentrel = 0;
}

$parents = [];
foreach($files as $fn) {
    $entities = [];
    $f=fopen($fn, "r");
    if($f) {
        $line = "";
        while(!feof($f) && trim($line) != "DATA;") $line = fgets($f);
        $data = explode(";",preg_replace("|/\*.*?\*/|U","",str_replace("\r","",str_replace("\n","",
            fread($f, filesize($fn))))));
        fclose($f);
    }
    foreach($data as $d)
        if(@trim($d)[0] == "#") {
            $l = explode("=", $d);
            $entities[intval(substr(trim($l[0]),1))] = trim(substr($d, strlen($l[0])+1));
        }
    if(intval($root)."" == $root)
        step_dump(intval($root), 0, "");
    else
        foreach($entities as $i=>$e)
            if(substr($e, 0, strlen($root)) == strtoupper($root))
                step_dump($i, 0, "");
}
if($parentrel) {
    ksort($parents);
    foreach($parents as $k=>$v) {
        $l = explode("\t",$k);
        echo(sprintf("%32s %s",$l[0],$l[1])."\n");
    }
}
