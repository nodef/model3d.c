<?php
/* tool to analyze and recursively dump STEP files. Also reading STEP files is a real pain in the ass. */

function step_dump($id, $l = 0)
{
    global $entities;
    $e = @$entities[$id];
    if($l >= 254) die("max level reached\n");
    echo(str_repeat("| ",$l)."#".$id." ".$e."\n");
    $a = explode(",", str_replace("(", ",", str_replace(")", ",", $e)));
    foreach($a as $d)
        if(@trim($d)[0] == "#" && $id != intval(substr(trim($d),1)))
            step_dump(intval(substr(trim($d),1)), $l+1);
}

if(!isset($_SERVER['argv'][2])) die("php stepanal.php <step file> <entity id | entity type>\n");

$entities = [];
$f=fopen($_SERVER['argv'][1], "r");
if($f) {
    $line = "";
    while(!feof($f) && trim($line) != "DATA;") $line = fgets($f);
    $data = explode(";",preg_replace("|/\*.*?\*/|U","",str_replace("\r","",str_replace("\n","",
        fread($f, filesize($_SERVER['argv'][1]))))));
    fclose($f);
}
foreach($data as $d)
    if(@trim($d)[0] == "#") {
        $l = explode("=", $d);
        $entities[intval(substr(trim($l[0]),1))] = trim(substr($d, strlen($l[0])+1));
    }
if(intval($_SERVER['argv'][2])."" == $_SERVER['argv'][2])
    step_dump(intval($_SERVER['argv'][2]), 0);
else
    foreach($entities as $i=>$e)
        if(substr($e, 0, strlen($_SERVER['argv'][2])) == strtoupper($_SERVER['argv'][2]))
            step_dump($i, 0);
