-- Seed: 200 записей в milling_tool_catalog
-- (100 общих записей без child_type_id и 100 записей с child_type_id=1001).
-- Запускать после миграций V3 и V4. global_id не указываем — триггер заполнит из global_object_registry.
-- Без изображений (image_exists = NULL).

-- cutting_materials заполняется каноническими токенами через запятую.
DO $$
DECLARE
  materials TEXT[] := ARRAY[
    'carbon_steel', 'alloy_steel', 'stainless_steel', 'cast_iron',
    'aluminum', 'brass', 'bronze', 'titanium',
    'superalloys', 'engineering_plastics'
  ];
  i INT;
  c_type BIGINT;
  cutting_d NUMERIC(10,3);
  corner_r NUMERIC(10,3);
  shank_d NUMERIC(10,3);
  overall_l NUMERIC(10,3);
  flute_l NUMERIC(10,3);
  taper_a NUMERIC(10,3);
  n TEXT;
  mat TEXT;
  idx1 INT;
  idx2 INT;
  cutter_type_text TEXT;
  tool_construction_text TEXT;
  mounting_type_text TEXT;
  tool_material_text TEXT;
BEGIN
  FOR c_type IN SELECT unnest(ARRAY[NULL::BIGINT, 1001::BIGINT])
  LOOP
    FOR i IN 1..100
    LOOP
      cutting_d := 3 + (random() * 22)::numeric(10,3);           -- 3–25 мм
      corner_r  := CASE WHEN random() < 0.35 THEN (random() * 6)::numeric(10,3) ELSE 0 END;
      shank_d   := 6 + (random() * 26)::numeric(10,3);           -- 6–32 мм
      overall_l := 80 + (random() * 120)::numeric(10,3);        -- 80–200 мм
      flute_l   := LEAST(20 + (random() * 60)::numeric(10,3), overall_l - 30);
      taper_a   := CASE WHEN random() < 0.2 THEN (random() * 30)::numeric(10,3) ELSE 0 END;

      n := 'Фреза концевая D' || round(cutting_d)::text || ' R' || round(corner_r)::text;

      idx1 := 1 + (random() * 10)::int;
      idx2 := 1 + (random() * 10)::int;
      IF idx1 = idx2 OR random() < 0.5 THEN
        mat := materials[idx1];
      ELSE
        mat := materials[idx1] || ', ' || materials[idx2];
      END IF;

      IF c_type IS NOT NULL AND c_type = 1001 THEN
        cutter_type_text := 'end_mill';
        tool_construction_text := 'solid';
        mounting_type_text := 'shank';
        tool_material_text := 'carbide';
        n := 'Фреза концевая монолитная D' || round(cutting_d)::text || ' R' || round(corner_r)::text;
      ELSE
        cutter_type_text := 'face_mill';
        tool_construction_text := 'indexable';
        mounting_type_text := 'arbor';
        tool_material_text := 'steel_body';
        n := 'Фреза торцевая сборная D' || round(cutting_d)::text;
      END IF;

      INSERT INTO public.milling_tool_catalog (
        name,
        cutting_materials,
        child_type_id,
        cutter_type,
        tool_construction,
        brand_id,
        shank_type_id,
        mounting_type,
        coolant_through,
        shank_diameter_mm,
        overall_length_mm,
        cutting_diameter_mm,
        flute_length_mm,
        corner_radius_mm,
        taper_angle_deg,
        teeth_count,
        max_ramp_angle_deg,
        qty_on_stock,
        qty_in_use,
        notes,
        image_exists,
        tool_material,
        is_deleted
      ) VALUES (
        n,
        mat,
        c_type,
        cutter_type_text,
        tool_construction_text,
        (random() * 6)::int,
        (random() * 6)::int,
        mounting_type_text,
        random() < 0.5,
        round(shank_d, 3),
        round(overall_l, 3),
        round(cutting_d, 3),
        round(flute_l, 3),
        round(corner_r, 3),
        round(taper_a, 3),
        (random() * 7)::int,
        round((1 + random() * 14)::numeric, 3),
        (random() * 21)::int,
        (random() * 6)::int,
        NULL,
        NULL,
        tool_material_text,
        false
      );
    END LOOP;
  END LOOP;
END $$;
