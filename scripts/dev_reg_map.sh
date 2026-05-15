#!/bin/bash

file=/etc/ndc.conf

if [ -f $file ]; then
	rm $file
fi

cnt=`cxl list | grep '"region":' | wc -l`


for ((i=0; i<cnt; i++));
do
	region=region$i
	echo ------- $region
	decoder=`cat /sys/bus/cxl/devices/$region/target0`
	echo $decoder

	endpoint=`readlink -f /sys/bus/cxl/devices/$decoder`
	IFS='/' read -ra parts <<< $endpoint
	endpoint="${parts[7]}"
	echo $endpoint

	mem=`readlink -f /sys/bus/cxl/devices/$endpoint/uport`
	IFS='/' read -ra parts <<< $mem
	mem="${parts[6]}"
	echo $mem

	pci=`readlink -f /sys/bus/cxl/devices/$mem`
	echo $pci

	ndc_mem=`ls $pci/.. | grep "ndc_mem*"`

	echo $ndc_mem $region >> $file
done

cat $file
