-- Seed: 200 записей в milling_tool_catalog (100 с child_type_id=0, 100 с child_type_id=1001).
-- Запускать после миграций V3 и V4. global_id не указываем — триггер заполнит из global_object_registry.
-- Без изображений (image_exists = NULL).

-- Материалы с первого скрина (как в списке)
DO $$
DECLARE
  materials TEXT[] := ARRAY[
    'Сталь углеродистая', 'Сталь легированная', 'Нержавеющая сталь', 'Чугун',
    'Алюминий и сплавы', 'Латунь', 'Бронза', 'Титановые сплавы',
    'Жаропрочные сплавы', 'Пластики (инженерные)'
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
BEGIN
  FOR c_type IN SELECT unnest(ARRAY[0::BIGINT, 1001::BIGINT])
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

      INSERT INTO public.milling_tool_catalog (
        name,
        cutting_materials,
        child_type_id,
        brand_id,
        shank_type_id,
        coolant_through,
        shank_diameter_mm,
        overall_length_mm,
        cutting_diameter_mm,
        flute_length_mm,
        corner_radius_mm,
        taper_angle_deg,
        flutes_count,
        qty_on_stock,
        qty_in_use,
        notes,
        image_exists,
        is_deleted
      ) VALUES (
        n,
        mat,
        c_type,
        (random() * 6)::int,
        (random() * 6)::int,
        random() < 0.5,
        round(shank_d, 3),
        round(overall_l, 3),
        round(cutting_d, 3),
        round(flute_l, 3),
        round(corner_r, 3),
        round(taper_a, 3),
        (random() * 7)::int,
        (random() * 21)::int,
        (random() * 6)::int,
        NULL,
        NULL,
        false
      );
    END LOOP;
  END LOOP;
END $$;
