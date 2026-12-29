<?xml version="1.0" encoding="UTF-8"?>
<tileset version="1.10" tiledversion="1.10.2" name="Ground" tilewidth="16" tileheight="16" tilecount="8" columns="4">
 <transformations hflip="1" vflip="0" rotate="1" preferuntransformed="0"/>
 <image source="Ground.png" width="64" height="32"/>
 <tile id="0" probability="0.5"/>
 <tile id="1">
  <properties>
   <property name="OneWay" type="bool" value="true"/>
  </properties>
  <objectgroup draworder="index">
   <object id="1" x="0" y="0" width="16" height="16"/>
  </objectgroup>
 </tile>
 <tile id="2">
  <objectgroup draworder="index">
   <object id="1" x="0" y="8">
    <polygon points="0,0 16,0 16,8 0,8"/>
   </object>
   <object id="2" x="0" y="0">
    <point/>
   </object>
  </objectgroup>
 </tile>
 <tile id="6">
  <animation>
   <frame tileid="6" duration="100"/>
   <frame tileid="7" duration="250"/>
  </animation>
 </tile>
 <wangsets>
  <wangset name="Grass" type="corner" tile="-1">
   <wangcolor name="" color="#00ff00" tile="-1" probability="1"/>
   <wangtile tileid="0" wangid="0,1,0,1,0,1,0,1"/>
   <wangtile tileid="1" wangid="0,0,0,1,0,0,0,0"/>
  </wangset>
  <wangset name="Path" type="mixed" tile="-1">
   <wangcolor name="Dirt" color="#804000" tile="-1" probability="1"/>
   <wangcolor name="Stone" color="#808080" tile="-1" probability="1"/>
   <wangtile tileid="2" wangid="1,1,1,1,1,1,1,1"/>
   <wangtile tileid="3" wangid="2,2,2,1,1,1,2,2"/>
  </wangset>
  <wangset name="Fence" type="edge" tile="-1">
   <wangcolor name="Low" color="#ff0000" tile="-1" probability="1"/>
   <wangcolor name="High" color="#0000ff" tile="-1" probability="1"/>
   <wangtile tileid="4" wangid="2,0,1,0,1,0,2,0"/>
   <wangtile tileid="5" wangid="2,0,2,0,2,0,2,0"/>
   <wangtile tileid="0" wangid="1,0,1,0,1,0,1,0"/>
  </wangset>
 </wangsets>
</tileset>
