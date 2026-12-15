$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$dest = Join-Path $root 'build/visiondrive/model'
New-Item -ItemType Directory -Force $dest | Out-Null
$archive = Join-Path $dest 'ssd.zip'
$url = 'https://storage.googleapis.com/download.tensorflow.org/models/tflite/coco_ssd_mobilenet_v1_1.0_quant_2018_06_29.zip'
Invoke-WebRequest -UseBasicParsing $url -OutFile $archive
Expand-Archive $archive $dest -Force
Get-FileHash (Join-Path $dest 'detect.tflite')

$classifier = Join-Path $root 'build/visiondrive/classify.tflite'
Invoke-WebRequest -UseBasicParsing 'https://raw.githubusercontent.com/tflite-soc/tensorflow-models/master/mobilenet-v1/mobilenet_v1_1.0_224_quant.tflite' -OutFile $classifier
Get-FileHash $classifier
