-- V5: базовая карточка детали.
-- Взаимодействие:
-- - Использует public.global_object_registry из V3 (FK по global_id + sync-триггер).
-- - Поля image_preview и blueprint_details_count заполняются/поддерживаются в V6 и V7.
-- - Поле tech_process_count заполняется/поддерживается в V8.
CREATE TABLE IF NOT EXISTS public.details_catalog (
    -- id: первичный ключ детали
    id BIGSERIAL PRIMARY KEY,
    -- global_id: глобальный идентификатор записи из реестра
    global_id BIGINT NOT NULL,

    -- базовая идентификация детали
    part_number TEXT NOT NULL,
    name TEXT NOT NULL,
    description TEXT NULL,

    -- базовые инженерные характеристики детали
    weight_kg NUMERIC(12, 3) NULL,
    length_mm NUMERIC(12, 3) NULL,
    width_mm NUMERIC(12, 3) NULL,
    height_mm NUMERIC(12, 3) NULL,
    blank_type TEXT NULL,
    material TEXT NULL,
    surface_treatment TEXT NULL,
    hardness TEXT NULL,

    -- вспомогательные поля
    manufacturer TEXT NULL,
    supplier TEXT NULL,
    notes TEXT NULL,

    -- image_preview: ID главного изображения в public.detail_images (FK добавляется в V6)
    image_preview BIGINT NULL,

    -- blueprint_details_count: количество blueprint-записей детали (поддерживается триггером из V7)
    blueprint_details_count BIGINT NULL DEFAULT 0,
    -- tech_process_count: количество не удаленных техпроцессов детали (поддерживается триггером из V8)
    tech_process_count BIGINT NULL DEFAULT 0,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT details_catalog_global_id_uniq UNIQUE (global_id),
    CONSTRAINT details_catalog_id_global_id_uniq UNIQUE (id, global_id),
    CONSTRAINT details_catalog_id_part_number_uniq UNIQUE (id, part_number),
    CONSTRAINT details_catalog_part_number_uniq UNIQUE (part_number),
    CONSTRAINT details_catalog_global_id_fk
      FOREIGN KEY (global_id)
      REFERENCES public.global_object_registry(global_id),
    CONSTRAINT details_catalog_weight_nonnegative_chk
      CHECK (weight_kg IS NULL OR weight_kg >= 0),
    CONSTRAINT details_catalog_length_nonnegative_chk
      CHECK (length_mm IS NULL OR length_mm >= 0),
    CONSTRAINT details_catalog_width_nonnegative_chk
      CHECK (width_mm IS NULL OR width_mm >= 0),
    CONSTRAINT details_catalog_height_nonnegative_chk
      CHECK (height_mm IS NULL OR height_mm >= 0),
    CONSTRAINT details_catalog_blueprint_count_nonnegative_chk
      CHECK (blueprint_details_count IS NULL OR blueprint_details_count >= 0),
    CONSTRAINT details_catalog_tech_process_count_nonnegative_chk
      CHECK (tech_process_count IS NULL OR tech_process_count >= 0)
);

CREATE INDEX IF NOT EXISTS idx_details_catalog_part_number
    ON public.details_catalog (part_number);

CREATE INDEX IF NOT EXISTS idx_details_catalog_name
    ON public.details_catalog (name);

CREATE INDEX IF NOT EXISTS idx_details_catalog_soft_delete
    ON public.details_catalog (is_deleted, deleted_at);

-- Trigger function: sync_details_catalog_to_registry
-- Что делает:
-- - BEFORE INSERT: гарантирует наличие записи в global_object_registry для object_type='detail'
--   и записывает полученный global_id обратно в NEW.global_id.
-- - AFTER DELETE: удаляет запись из global_object_registry для удаляемой детали.
-- Зачем нужен:
-- - Поддерживает согласованность между локальной таблицей деталей и глобальным реестром объектов.
CREATE OR REPLACE FUNCTION public.sync_details_catalog_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.details_catalog_id_seq');
    END IF;

    IF (NEW.global_id IS NULL) THEN
      INSERT INTO public.global_object_registry (object_type, object_id)
      VALUES ('detail', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    ELSE
      INSERT INTO public.global_object_registry (global_id, object_type, object_id)
      VALUES (NEW.global_id, 'detail', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'detail'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_details_catalog_to_registry ON public.details_catalog;
DROP TRIGGER IF EXISTS trg_sync_details_catalog_to_registry_insert ON public.details_catalog;
DROP TRIGGER IF EXISTS trg_sync_details_catalog_to_registry_delete ON public.details_catalog;

-- Триггеры: BEFORE INSERT и AFTER DELETE (два триггера для обхода FK при удалении из registry).
CREATE TRIGGER trg_sync_details_catalog_to_registry_insert
BEFORE INSERT ON public.details_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_details_catalog_to_registry();

CREATE TRIGGER trg_sync_details_catalog_to_registry_delete
AFTER DELETE ON public.details_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_details_catalog_to_registry();
